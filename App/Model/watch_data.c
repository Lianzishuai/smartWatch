#include "watch_data.h"
#include "main.h"
#include "cmsis_os2.h"

/* 每次只在复制一份结构期间持锁。所有驱动 I/O、算法和 LVGL 绘制均在锁外。 */
static watch_data_t data;
static osMutexId_t guard;
static osMessageQueueId_t queues[QUEUE_COUNT];

void watch_data_init(void)
{
    const osMutexAttr_t attr = {.name="snapshot", .attr_bits=osMutexPrioInherit};
    guard = osMutexNew(&attr);
    if (!guard) Error_Handler();
    for (unsigned i=0; i<QUEUE_COUNT; i++) {
        queues[i]=osMessageQueueNew(8,sizeof(WatchCmd),NULL);
        if (!queues[i]) Error_Handler();
    }
}
void watch_snapshot(watch_data_t *out)
{
    osMutexAcquire(guard,osWaitForever);
    *out=data;
    osMutexRelease(guard);
}

#define PUBLISH(field, type) \
    void publish_##field(const type *v) { \
        osMutexAcquire(guard,osWaitForever); \
        data.field=*v; \
        osMutexRelease(guard); \
    }
PUBLISH(clock,ClockData)
PUBLISH(motion,MotionData)
PUBLISH(health,HealthData)
PUBLISH(env,EnvData)

bool watch_request(WatchCmd cmd)
{
    WatchQueue q=cmd==REMEASURE ? HEALTH_QUEUE : cmd==SYNC_TIME ? CLOCK_QUEUE : MOTION_QUEUE;
    return osMessageQueuePut(queues[q],&cmd,0,0)==osOK;
}

bool watch_next(WatchQueue q, WatchCmd *cmd)
{
    return osMessageQueueGet(queues[q],cmd,NULL,0)==osOK;
}
