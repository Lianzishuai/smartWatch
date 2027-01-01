#include "watch_services.h"
#include "i2c.h"
#include "rtc.h"
#include "cmsis_os2.h"

#include "watch_guard.h"
#include "ap3216c.h"
#include "max30102.h"
#include <string.h>

/* 每颗器件只有一个业务任务提交请求。MPU 两个候选地址共用一个槽。
 * 队列传递静态槽指针，绝不保存调用者栈上的读写缓冲区。 */
enum { TOUCH, IMU, PULSE, LIGHT, CLIMATE, DEVICES };
enum { REG_READ, REG_WRITE, SHT_SEND, SHT_RECV };
enum { MAX_BURST=3, MAX_BYTES=32*6, QUEUE_MS=30, RESULT_MS=60 };
typedef struct {
    osSemaphoreId_t complete;
    bool pending;                 /* 仅提交方访问，超时后仍保留槽位 */
    uint8_t op,addr,reg;
    uint16_t len;
    uint32_t submitted;
    int result;
    uint8_t data[MAX_BYTES];      /* MAX30102 的整批 FIFO 读不能拆开 */
} Request;
static Request slots[DEVICES];
static osMessageQueueId_t urgent,normal;
static osSemaphoreId_t ready;
static unsigned burst;

static osTimerId_t motor_timer;
static void motor_off(void *unused)
{
    (void)unused;
    HAL_GPIO_WritePin(MOTOR_GPIO_Port,MOTOR_Pin,GPIO_PIN_RESET);
}

void board_services_init(void)
{
    /* 两条 FIFO 各容纳该组所有设备。计数信号量合并唤醒，避免轮询空队列。 */
    urgent=osMessageQueueNew(3,sizeof(Request *),NULL);
    normal=osMessageQueueNew(2,sizeof(Request *),NULL);
    ready=osSemaphoreNew(DEVICES,0,NULL);
    for (unsigned i=0;i<DEVICES;i++) {
        slots[i].complete=osSemaphoreNew(1,0,NULL);
        if (!slots[i].complete) Error_Handler();
    }
    motor_timer=osTimerNew(motor_off,osTimerOnce,NULL,NULL);
    if (!urgent || !normal || !ready || !motor_timer) Error_Handler();
}

bool board_vibrate(void)
{
    /* 底板 J6 第 9 脚对应 PC7，扩展板 Q11 低端驱动，高电平有效。 */
    HAL_GPIO_WritePin(MOTOR_GPIO_Port,MOTOR_Pin,GPIO_PIN_SET);
    if (osTimerStart(motor_timer,200)==osOK) return true;
    motor_off(NULL);
    return false;
}

/* DR0 由校时模块使用。写入日标记放在最后，跨日中断时不恢复前一天的数。 */
bool board_read_steps(uint32_t date,uint32_t *steps)
{
    if (HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR1)!=(date ^ 0x57540000U)) return false;
    *steps=HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR2);
    return *steps<=400000U;
}
void board_save_steps(uint32_t date,uint32_t steps)
{
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR2,steps);
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR1,date ^ 0x57540000U);
}

/* 只在事务边界调度。两队列都非空时，每三笔高优先级后让普通队列走一笔。 */
static Request *next_request(void)
{
    Request *r=NULL;
    if (burst>=MAX_BURST && osMessageQueueGet(normal,&r,NULL,0)==osOK) {
        burst=0;
        return r;
    }
    if (osMessageQueueGet(urgent,&r,NULL,0)==osOK) {
        if (burst<MAX_BURST) ++burst;
        return r;
    }
    if (osMessageQueueGet(normal,&r,NULL,0)==osOK) burst=0;
    return r;
}

/* 只有总线任务调用 HAL。过期请求直接退回，避免补发陈旧的配置命令。
 * 无符号差值允许系统节拍回绕。本工程每个节拍为 1 ms。 */
static int execute(Request *r)
{
    if ((uint32_t)(osKernelGetTickCount()-r->submitted)>=QUEUE_MS) return -1;
    const uint16_t addr=(uint16_t)(r->addr<<1);
    HAL_StatusTypeDef rc;
    switch (r->op) {
    case REG_READ:
        rc=HAL_I2C_Mem_Read(&hi2c1,addr,r->reg,I2C_MEMADD_SIZE_8BIT,r->data,r->len,25);
        break;
    case REG_WRITE:
        rc=HAL_I2C_Mem_Write(&hi2c1,addr,r->reg,I2C_MEMADD_SIZE_8BIT,r->data,r->len,15);
        break;
    case SHT_SEND:
        rc=HAL_I2C_Master_Transmit(&hi2c1,addr,r->data,1,10);
        break;
    case SHT_RECV:
        rc=HAL_I2C_Master_Receive(&hi2c1,addr,r->data,3,10);
        /* 非保持模式下，NACK 表示转换未完成，留给温湿度状态机稍后重试。 */
        if (rc!=HAL_OK && HAL_I2C_GetError(&hi2c1)==HAL_I2C_ERROR_AF) return 1;
        break;
    default: return -1;
    }
    return rc==HAL_OK ? 0 : -1;
}

static void service_once(uint32_t timeout)
{
    if (osSemaphoreAcquire(ready,timeout)!=osOK) return;
    Request *r=next_request();
    if (!r) { Error_Handler(); return; }
    r->result=execute(r);
    if (osSemaphoreRelease(r->complete)!=osOK) Error_Handler();
}

#ifndef UI_HOST_TEST
void StartTask_I2C(void *argument)
{
    (void)argument;
    for (;;) {
        /* 无请求时阻塞，最长 250 ms 醒来一次，空闲也能向看门狗报到。 */
        service_once(250);
        guard_progress(GUARD_I2C);
    }
}
#endif

static int transfer(uint8_t op,uint8_t addr,uint8_t reg,const uint8_t *src,uint8_t *dst,size_t n)
{
    unsigned id;
    switch (addr) {
    case 0x38: id=TOUCH; break;
    case 0x68: case 0x69: id=IMU; break;
    case MAX30102_ADDR7: id=PULSE; break;
    case AP3216C_ADDR7: id=LIGHT; break;
    case SHT20_ADDR7: id=CLIMATE; break;
    default: return -1;
    }
    if (!n || n>MAX_BYTES || (!src && !dst)) return -1;
    Request *r=&slots[id];
    /* 上一笔等待超时后，必须先收到并丢弃迟到的完成信号，才可重用该槽。
     * 未完成时立即返回忙，既不覆盖在途数据，也不会把旧结果交给新请求。 */
    if (r->pending && osSemaphoreAcquire(r->complete,0)!=osOK) return -1;
    r->pending=false;
    r->op=op; r->addr=addr; r->reg=reg; r->len=(uint16_t)n;
    if (src) memcpy(r->data,src,n);
    r->submitted=osKernelGetTickCount();
    if (osMessageQueuePut(id<=PULSE ? urgent : normal,&r,0,0)!=osOK) return -1;
    r->pending=true;
    if (osSemaphoreRelease(ready)!=osOK) Error_Handler();
#ifdef UI_HOST_TEST
    /* 单线程模拟器在这里运行同一套出队和 HAL 调用逻辑。 */
    service_once(0);
#endif
    if (osSemaphoreAcquire(r->complete,RESULT_MS)!=osOK) return -1;
    r->pending=false;
    if (dst && r->result==0) memcpy(dst,r->data,n);
    return r->result;
}

static int read_regs(void *ctx,uint8_t addr,uint8_t reg,uint8_t *p,size_t n)
{
    (void)ctx;
    return transfer(REG_READ,addr,reg,NULL,p,n);
}
static int write_regs(void *ctx,uint8_t addr,uint8_t reg,const uint8_t *p,size_t n)
{
    (void)ctx;
    return transfer(REG_WRITE,addr,reg,p,NULL,n);
}
static void wait_ms(void *ctx,uint32_t ms) { (void)ctx; osDelay(ms+1); }
sensor_bus_t board_sensor_bus(void) { return (sensor_bus_t){NULL,read_regs,write_regs,wait_ms}; }

bool board_touch_report(uint8_t data[5]) { return read_regs(NULL,0x38,2,data,5)==0; }

static int sht_command(void *ctx,uint8_t cmd)
{
    (void)ctx;
    return transfer(SHT_SEND,SHT20_ADDR7,0,&cmd,NULL,1);
}
static int sht_read(void *ctx,uint8_t frame[3])
{
    (void)ctx;
    return transfer(SHT_RECV,SHT20_ADDR7,0,NULL,frame,3);
}
sht20_bus_t board_climate_bus(void) { return (sht20_bus_t){NULL,sht_command,sht_read}; }
