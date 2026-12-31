#include "watch_services.h"
#include "max30102.h"
#include <string.h>

static max30102_t sensor;
static max30102_sample_t samples[MAX30102_WINDOW_SAMPLES];
static max30102_history_t history;
static unsigned used, misses;
static HealthData state;
static uint32_t retry_at,last_data;
static bool waiting;

static void clear_samples(HealthState reason)
{
    used=misses=0;
    history.used=0;
    state=(HealthData){.state=reason};
}

/* 从最近的真实红外样本取 46 个四点均值，绘图做幅度归一化，不改变算法输入。 */
static void waveform(void)
{
    const unsigned n=used<184 ? used/4 : 46;
    uint32_t points[46],lo=UINT32_MAX,hi=0;
    for (unsigned i=0;i<n;i++) {
        unsigned j=used-4*n+i*4;
        points[i]=(samples[j].ir+samples[j+1].ir+samples[j+2].ir+samples[j+3].ir)/4;
        if (points[i]<lo) lo=points[i];
        if (points[i]>hi) hi=points[i];
    }
    memset(state.wave,0,sizeof state.wave);
    if (hi<=lo+64U) return;
    for (unsigned i=0;i<n;i++)
        state.wave[46-n+i]=(int)((points[i]-lo)*36U/(hi-lo))-18;
}

static void process_sample(max30102_sample_t s)
{
    if (s.ir<5000U || s.ir==0x3FFFFU) {
        clear_samples(s.ir<5000U ? NO_FINGER : SATURATED);
        return;
    }
    if (s.red<5000U || s.red==0x3FFFFU) {
        history.used=0;
        state.oxygen=0;
    }
    if (!used) state.state=COLLECTING;
    samples[used++]=s;
    if (used<MAX30102_WINDOW_SAMPLES) return;
    max30102_result_t result;
    int rc=max30102_estimate(samples,used,&result);
    bool stable=max30102_stable_spo2(&history,&result);
    state.oxygen=stable ? (uint8_t)result.spo2_percent : 0;
    state.pulse=result.heart_rate_valid ? (uint8_t)result.heart_rate_bpm : 0;
    if (rc!=SENSOR_OK || !state.pulse) {
        if (misses<2) ++misses;
        state.state=misses<2 ? CHECKING : UNSTABLE;
    } else {
        misses=0;
        state.state=stable ? SIGNAL_OK : CHECKING;
    }
    used-=MAX30102_SAMPLE_HZ;
    memmove(samples,samples+MAX30102_SAMPLE_HZ,used*sizeof(*samples));
}

void health_tick(uint32_t now)
{
    WatchCmd cmd;
    while (watch_next(HEALTH_QUEUE,&cmd)) {
        /* 同时清硬件 FIFO，避免重新测量带入上次样本。 */
        sensor.ready=waiting=false;
        clear_samples(COLLECTING);
    }
    if (!sensor.ready) {
        if (waiting && (int32_t)(now-retry_at)<0) return;
        sensor_bus_t bus=board_sensor_bus();
        if (max30102_init(&sensor,&bus)!=SENSOR_OK) goto offline;
        clear_samples(NO_FINGER);
        waiting=false;
        last_data=now;
    }
    max30102_sample_t batch[32];
    size_t n=0;
    int rc=max30102_read_fifo(&sensor,batch,32,&n);
    if (rc==SENSOR_ENODATA) {
        if (now-last_data>=500) goto offline;
    } else if (rc==SENSOR_EOVERFLOW) {
        clear_samples(CHECKING);
    } else if (rc!=SENSOR_OK) goto offline;
    else {
        last_data=now;
        for (size_t i=0;i<n;i++) process_sample(batch[i]);
        state.updated=now;
        waveform();
    }
    publish_health(&state);
    return;
offline:
    sensor.ready=false;
    waiting=true;
    retry_at=now+1000;
    clear_samples(NO_SENSOR);
    publish_health(&state);
}
