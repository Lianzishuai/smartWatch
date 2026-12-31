#include "watch_services.h"
#include "max30102.h"
#include <string.h>

static max30102_t sensor;
static max30102_sample_t samples[MAX30102_WINDOW_SAMPLES];
static max30102_history_t history;
static unsigned used;
/* 首次失效后最多保留两秒，两项单独计时，坏窗不能延长显示。 */
enum { HOLD_MS=2000 };
typedef struct { bool active; uint32_t since; } Hold;
static Hold pulse_hold, oxygen_hold;

static void refresh_value(uint8_t *shown, Hold *hold, uint8_t value, uint32_t now)
{
    if (value) {
        *shown=value;
        hold->active=false;
    } else if (*shown && !hold->active) {
        hold->since=now;
        hold->active=true;
    }
}

static void expire(uint8_t *shown, Hold *hold, uint32_t now)
{
    if (hold->active && now-hold->since>=HOLD_MS) {
        *shown=0;
        hold->active=false;
    }
}

static HealthData state;
static uint32_t retry_at,last_data;
static bool waiting;

static void clear_samples(HealthState reason)
{
    used=0;
    pulse_hold.active=oxygen_hold.active=false;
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

static void process_sample(max30102_sample_t s, uint32_t now)
{
    if (s.ir<5000U || s.ir==0x3FFFFU) {
        clear_samples(s.ir<5000U ? NO_FINGER : SATURATED);
        return;
    }
    if (s.red<5000U || s.red==0x3FFFFU) {
        history.used=0;
        state.oxygen=0;
        oxygen_hold.active=false;
        if (state.state==SIGNAL_OK) state.state=UNSTABLE;
    }
    if (!used) state.state=COLLECTING;
    samples[used++]=s;
    if (used<MAX30102_WINDOW_SAMPLES) return;
    max30102_result_t result;
    int rc=max30102_estimate(samples,used,&result);
    bool candidate=result.spo2_valid;
    bool stable=max30102_stable_spo2(&history,&result);
    bool pulse_ok=rc==SENSOR_OK && result.heart_rate_valid;
    refresh_value(&state.pulse,&pulse_hold,pulse_ok ? (uint8_t)result.heart_rate_bpm : 0,now);
    refresh_value(&state.oxygen,&oxygen_hold,stable ? (uint8_t)result.spo2_percent : 0,now);
    if (stable) state.state=SIGNAL_OK;
    else if (pulse_ok && candidate && history.used<3) state.state=CHECKING;
    else state.state=UNSTABLE;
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
        clear_samples(COLLECTING);
    } else if (rc!=SENSOR_OK) goto offline;
    else {
        last_data=now;
        for (size_t i=0;i<n;i++) process_sample(batch[i],now);
        state.updated=now;
        waveform();
    }
    expire(&state.pulse,&pulse_hold,now);
    expire(&state.oxygen,&oxygen_hold,now);
    HealthData display=state;
    if (pulse_hold.active || oxygen_hold.active) display.state=RECHECK;
    publish_health(&display);
    return;
offline:
    sensor.ready=false;
    waiting=true;
    retry_at=now+1000;
    clear_samples(NO_SENSOR);
    publish_health(&state);
}
