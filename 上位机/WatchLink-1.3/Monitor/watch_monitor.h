/* WatchLink task monitor v1.3, single-core FreeRTOS. See PORTING.md.
 * Include from FreeRTOSConfig.h; define WLMON_IMPLEMENTATION in one C file
 * AFTER including task.h, then include this file again. No LCD/serial dependency. */
#ifndef WATCH_MONITOR_H
#define WATCH_MONITOR_H
#ifndef __ASSEMBLER__
#include <stdint.h>
#ifndef WLMON_LIMIT
#define WLMON_LIMIT 24
#endif
#if WLMON_LIMIT < 1 || WLMON_LIMIT > 24
#error "WatchLink v1: choose WLMON_LIMIT between 1 and 24"
#endif
#define WLMON_FRAME_SIZE (47u + WLMON_LIMIT * 40u)
#ifdef __cplusplus
extern "C" {
#endif
void wlmon_switch(const void *task);
void wlmon_delete(const void *task);
void wlmon_stack(const void *task, uint32_t bytes, uint8_t allocation);
void wlmon_stop(void);
uint16_t wlmon_frame(uint8_t *dst, uint16_t capacity, const uint32_t *lv_pool);
#ifdef __cplusplus
}
#endif
/* Optional call from prvInitialiseNewTask, or call wlmon_stack at creation. */
#define WLMON_RECORD(t,words,kind) wlmon_stack((t),(uint32_t)(words)*sizeof(StackType_t),(kind))
#ifndef traceTASK_SWITCHED_IN
#define traceTASK_SWITCHED_IN() wlmon_switch((const void *)pxCurrentTCB)
#endif
#ifndef traceTASK_DELETE
#define traceTASK_DELETE(t) wlmon_delete((const void *)(t))
#endif
#endif
#endif

#if defined(WLMON_IMPLEMENTATION) && !defined(WLMON_DEFINED)
#define WLMON_DEFINED
#include <string.h>
#if !configUSE_TRACE_FACILITY || !INCLUDE_xTaskGetIdleTaskHandle || !INCLUDE_xTaskGetCurrentTaskHandle
#error "Enable trace facility, current task handle and idle handle in FreeRTOSConfig.h"
#endif
#if defined(configNUMBER_OF_CORES) && configNUMBER_OF_CORES != 1
#error "WatchLink monitor expects a single-core scheduler"
#endif
/* WLMON_US must return a continuous 32-bit microsecond counter, including
 * while idle. Without a suitable counter only state/heap/stack are sent. */
#ifdef WLMON_U5_TIM5
#if defined(WLMON_US) || !defined(WLMON_UART)
#error "WLMON_U5_TIM5 requires WLMON_UART and owns the clock source"
#endif
static uint8_t wl_timer_ok;
#define WLMON_US() (wl_timer_ok ? TIM5->CNT : 0u)
#endif
#ifndef WLMON_US
#define WLMON_US() 0u
#endif
typedef struct {
    const void *handle;
    uint32_t elapsed, size;
    uint8_t allocation;
} WlSlot;
static WlSlot wl_slots[WLMON_LIMIT];
static TaskStatus_t wl_status[WLMON_LIMIT];
static volatile uint8_t wl_on;
static WlSlot *wl_current;
static uint32_t wl_start, wl_last, wl_retired;
static TickType_t wl_tick;
static uint8_t wl_missing;

static WlSlot *wl_slot(const void *task)
{
    WlSlot *empty = NULL;
    for (unsigned i=0; i<WLMON_LIMIT; ++i) {
        WlSlot *s = &wl_slots[i];
        if (s->handle == task) return s;
        if (!s->handle && !empty) empty=s;
    }
    if (empty) empty->handle=task;
    return empty;
}

void wlmon_stack(const void *task, uint32_t bytes, uint8_t allocation)
{
    if (!task) return;
    taskENTER_CRITICAL();
    WlSlot *s=wl_slot(task);
    if (s) { s->size=bytes; s->allocation=allocation; }
    taskEXIT_CRITICAL();
}

static void wl_charge(uint32_t now)
{
    if (wl_current) wl_current->elapsed += now-wl_last;
    else wl_retired += now-wl_last;
    wl_last=now;
}

void wlmon_switch(const void *task)
{
    if (!wl_on) return;
    wl_charge(WLMON_US());
    wl_current=wl_slot(task);
    if (!wl_current) wl_missing=1;
}

/* Called inside the kernel deletion critical section, before TCB reuse. */
void wlmon_delete(const void *task)
{
    for (unsigned i=0; i<WLMON_LIMIT; ++i) {
        WlSlot *s=&wl_slots[i];
        if (s->handle!=task) continue;
        if (wl_on && s==wl_current) { wl_charge(WLMON_US()); wl_current=NULL; }
        if (wl_on) wl_retired+=s->elapsed;
        *s=(WlSlot){0};
        break;
    }
}

void wlmon_stop(void)
{
    taskENTER_CRITICAL();
    wl_on=0;
    wl_current=NULL;
    taskEXIT_CRITICAL();
}

static void wl_u32(uint8_t *d,uint32_t x)
{
    for(unsigned i=0;i<4;i++) d[i]=(uint8_t)(x>>(8*i));
}

/* Task context only, single producer, normally called every 1500 ms.
 * vTaskSuspendAll protects the names and handles until copied; IRQs remain
 * enabled during stack scans. The caller owns dst until its DMA completes. */
uint16_t wlmon_frame(uint8_t *dst,uint16_t capacity,const uint32_t *lv_pool)
{
    if (!dst || capacity<WLMON_FRAME_SIZE) return 0;
    uint8_t *p=dst+5;
    memset(p,0,40);
    p[0]=1; p[3]=WLMON_LIMIT;
    vTaskSuspendAll();
    UBaseType_t total=uxTaskGetNumberOfTasks();
    UBaseType_t count=total<=WLMON_LIMIT ? uxTaskGetSystemState(wl_status,WLMON_LIMIT,NULL) : 0;
    wl_u32(p+12,total);
    if (!count || count!=total) {
        p[1]=4; wl_on=0; wl_current=NULL;
    } else {
        uint32_t now=WLMON_US();
        TickType_t tick=xTaskGetTickCount();
        uint32_t span=now-wl_start;
        uint32_t ms=(uint32_t)(((uint64_t)(TickType_t)(tick-wl_tick)*1000u)/configTICK_RATE_HZ);
        if (wl_on) wl_charge(now);
        uint32_t sum=wl_retired;
        unsigned idle=0;
        TaskHandle_t idle_task=xTaskGetIdleTaskHandle();
        for (UBaseType_t i=0; i<count; ++i) {
            TaskStatus_t *t=&wl_status[i];
            if (t->eCurrentState==eDeleted) continue;
            WlSlot *s=wl_slot(t->xHandle);
            if (!s) wl_missing=1;
            uint8_t *r=p+40+40*p[2]++;
            memset(r,0,40);
            wl_u32(r,(uint32_t)t->xTaskNumber);
            if (s) {
                sum+=s->elapsed;
                wl_u32(r+4,s->elapsed);
                wl_u32(r+8,s->size);
                r[19]=s->allocation & 3u;
            }
            wl_u32(r+12,(uint32_t)t->usStackHighWaterMark*sizeof(StackType_t));
            r[16]=(uint8_t)t->uxCurrentPriority;
            r[17]=(uint8_t)(t->uxCurrentPriority>>8);
            r[18]=(uint8_t)t->eCurrentState;
            if (t->xHandle==idle_task) { r[19]|=4; ++idle; }
            unsigned k=0;
            while (k<19 && t->pcTaskName[k]) { r[20+k]=(uint8_t)t->pcTaskName[k]; ++k; }
#ifdef WLMON_STACK_POINTER
            /* Optional downward-growing stack snapshot. Keep the v1 NUL name
             * intact. Byte 36 = A5, then 24-bit LE bytes used, never an address.
             * Old firmware zero-fills the padding; unknown readings stay blank. */
            if (k < 16 && s && s->size && s->size <= 0xffffffu && t->pxStackBase) {
                uintptr_t base=(uintptr_t)t->pxStackBase;
                uintptr_t sp=WLMON_STACK_POINTER(t->xHandle);
                if (sp>=base && sp-base<=s->size && (sp-base)%sizeof(StackType_t)==0) {
                    uint32_t used=s->size-(uint32_t)(sp-base);
                    wl_u32(r+36,(used<<8)|0xa5u);
                }
            }
#endif
        }
        wl_u32(p+12,p[2]);
        uint8_t ok=(!wl_missing && idle==1 && ms>=250 && ms<=4500 &&
            span>=ms*1000u-50000u && span<=ms*1000u+50000u && sum==span);
        p[1]=!wl_on ? 2u : (ok ? 1u : 32u);
        wl_u32(p+4,span);
        wl_u32(p+8,wl_retired);
        for (unsigned i=0;i<WLMON_LIMIT;i++) wl_slots[i].elapsed=0;
        wl_current=wl_slot(xTaskGetCurrentTaskHandle());
        wl_missing=wl_current==NULL;
        wl_last=wl_start=now;
        wl_tick=tick;
        wl_retired=0;
        wl_on=1;
    }
#ifdef WLMON_HEAP4
    p[1]|=8;
    wl_u32(p+16,configTOTAL_HEAP_SIZE);
    wl_u32(p+20,xPortGetFreeHeapSize());
    wl_u32(p+24,xPortGetMinimumEverFreeHeapSize());
#endif
    if (lv_pool && lv_pool[0]) {
        p[1]|=16;
        for (unsigned i=0;i<3;i++) wl_u32(p+28+4*i,lv_pool[i]);
    }
    (void)xTaskResumeAll();
    uint16_t n=(uint16_t)(40+40*p[2]);
    dst[0]=0xa5;dst[1]=0x5a;dst[2]=0x85;dst[3]=(uint8_t)n;dst[4]=(uint8_t)(n>>8);
    uint16_t crc=0xffff;
    for (unsigned i=2;i<n+5u;i++) {
        crc^=(uint16_t)dst[i]<<8;
        for(unsigned j=0;j<8;j++) crc=(crc&0x8000)?(crc<<1)^0x1021:crc<<1;
    }
    dst[n+5]=(uint8_t)crc;dst[n+6]=(uint8_t)(crc>>8);
    return n+7;
}
/* Optional STM32 HAL standalone adapter. This UART must be owned by this
 * producer. Call periodically from one existing task, never an ISR. */
#ifdef WLMON_UART
void wlmon_poll(void)
{
    static uint8_t buf[WLMON_FRAME_SIZE];
    static TickType_t previous;
    static uint8_t started;
    TickType_t now=xTaskGetTickCount();
    if (started && (TickType_t)(now-previous)<pdMS_TO_TICKS(1500u)) return;
    if (WLMON_UART.gState!=HAL_UART_STATE_READY) return;
#ifdef WLMON_U5_TIM5
    if (!started) {
        uint32_t hz=HAL_RCC_GetPCLK1Freq();
        if (hz==SystemCoreClock && hz>=1000000u && hz%1000000u==0) {
            __HAL_RCC_TIM5_CLK_ENABLE();
            TIM5->CR1=0; TIM5->DIER=0;
            TIM5->PSC=hz/1000000u-1u;
            TIM5->ARR=UINT32_MAX;
            TIM5->EGR=TIM_EGR_UG; TIM5->SR=0;
            TIM5->CR1=TIM_CR1_CEN;
            wl_timer_ok=1;
        }
    }
#endif
    previous=now;
    started=1;
    uint16_t n=wlmon_frame(buf,sizeof buf,NULL);
    /* A failed enqueue drops one whole snapshot. Never spin on TX busy. */
    if (n) (void)HAL_UART_Transmit_IT(&WLMON_UART,buf,n);
}
#endif
#endif
