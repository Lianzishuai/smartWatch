#include "watch_services.h"
#include "i2c.h"
#include "rtc.h"
#include "cmsis_os2.h"

static osMutexId_t bus_lock;
static osTimerId_t motor_timer;
static void motor_off(void *unused)
{
    (void)unused;
    HAL_GPIO_WritePin(MOTOR_GPIO_Port,MOTOR_Pin,GPIO_PIN_RESET);
}

void board_services_init(void)
{
    const osMutexAttr_t attr={.name="I2C1",.attr_bits=osMutexPrioInherit};
    bus_lock=osMutexNew(&attr);
    motor_timer=osTimerNew(motor_off,osTimerOnce,NULL,NULL);
    if (!bus_lock || !motor_timer) Error_Handler();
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

/* 单笔事务持锁。触摸、SHT20 裸命令及其余三颗芯片的寄存器均走此锁。 */
static int read_regs(void *ctx,uint8_t addr,uint8_t reg,uint8_t *p,size_t n)
{
    (void)ctx;
    if (osMutexAcquire(bus_lock,30)!=osOK) return -1;
    HAL_StatusTypeDef rc=HAL_I2C_Mem_Read(&hi2c1,addr<<1,reg,I2C_MEMADD_SIZE_8BIT,p,(uint16_t)n,25);
    osMutexRelease(bus_lock);
    return rc==HAL_OK ? 0 : -1;
}
static int write_regs(void *ctx,uint8_t addr,uint8_t reg,const uint8_t *p,size_t n)
{
    (void)ctx;
    if (osMutexAcquire(bus_lock,30)!=osOK) return -1;
    HAL_StatusTypeDef rc=HAL_I2C_Mem_Write(&hi2c1,addr<<1,reg,I2C_MEMADD_SIZE_8BIT,(uint8_t *)p,(uint16_t)n,15);
    osMutexRelease(bus_lock);
    return rc==HAL_OK ? 0 : -1;
}
static void wait_ms(void *ctx,uint32_t ms) { (void)ctx; osDelay(ms+1); }
sensor_bus_t board_sensor_bus(void) { return (sensor_bus_t){NULL,read_regs,write_regs,wait_ms}; }

bool board_touch_report(uint8_t data[5]) { return read_regs(NULL,0x38,2,data,5)==0; }

static int sht_command(void *ctx,uint8_t cmd)
{
    (void)ctx;
    if (osMutexAcquire(bus_lock,30)!=osOK) return -1;
    HAL_StatusTypeDef rc=HAL_I2C_Master_Transmit(&hi2c1,SHT20_ADDR7<<1,&cmd,1,10);
    osMutexRelease(bus_lock);
    return rc==HAL_OK ? 0 : -1;
}
static int sht_read(void *ctx,uint8_t frame[3])
{
    (void)ctx;
    if (osMutexAcquire(bus_lock,30)!=osOK) return -1;
    HAL_StatusTypeDef rc=HAL_I2C_Master_Receive(&hi2c1,SHT20_ADDR7<<1,frame,3,10);
    int result=rc==HAL_OK ? 0 : HAL_I2C_GetError(&hi2c1)==HAL_I2C_ERROR_AF ? 1 : -1;
    osMutexRelease(bus_lock);
    return result;
}
sht20_bus_t board_climate_bus(void) { return (sht20_bus_t){NULL,sht_command,sht_read}; }
