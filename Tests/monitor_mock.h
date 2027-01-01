/* Host-only scheduler fixture. Production wire encoder and hooks below. */
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef uint32_t TickType_t,UBaseType_t,StackType_t;
typedef void *TaskHandle_t;
typedef struct {
    TaskHandle_t xHandle;
    const char *pcTaskName;
    unsigned xTaskNumber,uxCurrentPriority,eCurrentState,usStackHighWaterMark;
    uintptr_t pxStackBase;
} TaskStatus_t;
static TaskStatus_t mock[26];
static unsigned live,mtick,mclock,mlock;
#define configTICK_RATE_HZ 1000
#define configUSE_TRACE_FACILITY 1
#define INCLUDE_xTaskGetIdleTaskHandle 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define WLMON_HEAP4
enum {eDeleted=4};
#define WLMON_US() mclock
#define configTOTAL_HEAP_SIZE 65536u
#define xPortGetFreeHeapSize() 37440u
#define xPortGetMinimumEverFreeHeapSize() 35624u
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
#define vTaskSuspendAll() (++mlock)
#define xTaskResumeAll() (--mlock)
#define uxTaskGetNumberOfTasks() live
#define xTaskGetTickCount() mtick
#define xTaskGetIdleTaskHandle() mock[2].xHandle
#define xTaskGetCurrentTaskHandle() mock[1].xHandle
static unsigned uxTaskGetSystemState(TaskStatus_t *a,unsigned cap,void *total) {
    (void)total;assert(mlock && cap>=live); memcpy(a,mock,live*sizeof *a);return live;
}
static unsigned phase;
static uintptr_t mock_sp(TaskStatus_t *t) {
    /* 任务 0 的 SP 移动，任务 7 提供越界值。 */
    if (t==mock) return t->pxStackBase+16384u-(phase ? 768u : 512u);
    if (t==mock+7) return t->pxStackBase-4u;
    static const unsigned offsets[]={0,1632,352,1824,2632,5544,2712,0,864,1600};
    return t->pxStackBase+offsets[t-mock];
}
#define WLMON_STACK_POINTER(t) mock_sp(t)
#define WLMON_IMPLEMENTATION
#include "watch_monitor.h"
#undef xTaskGetTickCount
static void seed(unsigned count) {
    const char *names[]={"taskLVGL","taskWatchLink","IDLE","Tmr Svc","taskMotion","taskHealth","taskEnvironment","taskClock","taskHeartbeat","taskI2C"};
    unsigned sizes[]={16384,2048,512,2048,3072,6144,3072,4096,1024,2048};
    unsigned low[]={8352,744,308,192,684,208,112,164,768,1256};
    for (unsigned i=0;i<count;i++) {
        mock[i]=(TaskStatus_t){&mock[i],i<10?names[i]:"Worker",i+1,i==2?0:i==0?24:(i==1||i==8)?8:i==3?2:i==9?32:4,
            i==1?0:i==2?1:i==6?3:2,i<10?low[i]/4:32,0x20000000u+i*0x5000u};
        if (i<10 && sizes[i]) wlmon_stack(&mock[i],sizes[i],(i==2||i==3)?2:1);
    }
    live=count;
}
static void schedule(unsigned tick) {
    unsigned now=tick*1000u+0xfff00000u;
    if (wl_on) {
        const uint8_t pattern[]={21,18,20,23,25,37,26,27,19,20,22,28,55,35,21,20,18,17,19,23,28,48,76,52,34,31,29,23,24,21,19,18,22,25,39,62,42,31,26,23,20,26,34,38};
        unsigned pct=pattern[phase++%sizeof pattern],span=now-wl_start;
        unsigned link=span/1000u*52u,timer=span/1000u*3u,sensor=live>=5?span/1000u*22u:0;
        unsigned idle=span/100u*(100u-pct);
        mclock=wl_start+link;wlmon_switch(&mock[0]);
        mclock=now-idle-timer-sensor; wlmon_switch(&mock[3]);
        if(sensor){mclock+=timer;wlmon_switch(&mock[4]);}
        mclock=now-idle;wlmon_switch(&mock[2]);
        mclock=now;wlmon_switch(&mock[1]);
    }
    mtick=tick;mclock=now;
}
