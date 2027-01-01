#include "watch_guard.h"
#ifdef GUARD_TEST
#include "guard_mock.h"
#else
#include "rtc.h"
#include "stm32u5xx_ll_iwdg.h"
#endif

/* 每个业务任务只写自己的字节，心跳任务每秒检查一次。
 * 一轮喂狗周期内完成过一次处理即可，网络失败和传感器离线也算进展。 */
static volatile uint8_t done[GUARD_COUNT];
static uint8_t active, last_fault, last_missing;
static char last_name[16];
#define RECORD 0x57470000u
#define PENDING 0x48540000u
#define read_reg(n) HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR3+(n))
#define write_reg(n,v) HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR3+(n),(v))

/* DR0..2 留给 RTC 和步数。DR3 为提交标记，DR4..7 保存最多 15 字节任务名，
 * DR8 为本次运行的待复位状态。故障路径不申请内存、不等待互斥锁。 */
static void record(unsigned reason, unsigned missing, const char *name)
{
    write_reg(0,0);
    for (unsigned i=0;i<4;i++) {
        uint32_t word=0;
        for (unsigned j=0;j<4 && i*4+j<15 && name && *name;j++)
            word|=(uint32_t)(uint8_t)*name++ << (8*j);
        write_reg(i+1,word);
    }
    write_reg(0,RECORD | (missing<<8) | reason);
}

void guard_start(void)
{
    HAL_PWR_EnableBkUpAccess();
    uint32_t pending=read_reg(5);
    uint32_t saved=read_reg(0);
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST)) {
        /* 保留本轮已经写好的具体错误，避免被一般的看门狗原因覆盖。 */
        if (pending!=RECORD || (saved&0xffff0000u)!=RECORD)
            record(FAULT_IWDG,(pending&0xffff0000u)==PENDING ? pending&((1u<<GUARD_COUNT)-1u) : 0,0);
    }
    __HAL_RCC_CLEAR_RESET_FLAGS();
    write_reg(5,0);
    saved=read_reg(0);
    if ((saved&0xffff0000u)==RECORD) {
        last_fault=(uint8_t)saved;
        last_missing=(uint8_t)(saved>>8);
        for (unsigned i=0;i<4;i++) {
            uint32_t word=read_reg(i+1);
            for (unsigned j=0;j<4;j++) last_name[4*i+j]=(char)(word>>(8*j));
        }
        last_name[15]=0;
    }
    __HAL_DBGMCU_FREEZE_IWDG();
    /* LSI 标称 32 kHz，64 分频、4000 次计数，约 8 秒。 */
    LL_IWDG_Enable(IWDG);
    LL_IWDG_EnableWriteAccess(IWDG);
    LL_IWDG_SetPrescaler(IWDG,LL_IWDG_PRESCALER_64);
    LL_IWDG_SetReloadCounter(IWDG,3999u);
    while (!LL_IWDG_IsReady(IWDG)) { /* 配置异常时由硬件超时复位 */ }
    LL_IWDG_ReloadCounter(IWDG);
    active=1;
}

void guard_progress(unsigned id)
{
    if (id<GUARD_COUNT) done[id]=1;
}

void guard_check(void)
{
    static unsigned prior;
    unsigned missing=0;
    for (unsigned i=0;i<GUARD_COUNT;i++) if (!done[i]) missing|=1u<<i;
    if (missing!=prior) {
        write_reg(5,missing ? PENDING|missing : 0);
        prior=missing;
    }
    if (missing) return;
    for (unsigned i=0;i<GUARD_COUNT;i++) done[i]=0;
    LL_IWDG_ReloadCounter(IWDG);
}

void guard_failure(unsigned reason, const char *name)
{
    __disable_irq();
    if (active) {
        HAL_GPIO_WritePin(MOTOR_GPIO_Port,MOTOR_Pin,GPIO_PIN_RESET);
        record(reason,0,name);
        write_reg(5,RECORD);
        __DSB();
    }
#ifndef GUARD_TEST
    for (;;) { /* 不再喂狗，等待 IWDG 硬件复位 */ }
#endif
}

/* 只上报历史故障和任务名称，不传内存地址。 */
void guard_report(uint8_t *out)
{
    out[0]=1; out[1]=active; out[2]=last_fault; out[3]=last_missing & 63u;
    /* 保留旧版协议的六位掩码，新增总线任务漏报时使用原有名称字段。 */
    if (last_fault==FAULT_IWDG && (last_missing & (1u<<GUARD_I2C))) {
        static const char bus_name[16]="taskI2C";
        for (unsigned i=0;i<16;i++) out[4+i]=(uint8_t)bus_name[i];
        return;
    }
    for (unsigned i=0;i<16;i++) out[4+i]=(uint8_t)last_name[i];
}
