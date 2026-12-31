#include "watch_services.h"
#include "ap3216c.h"

static ap3216c_t ap;
static sht20_t sht;
static EnvData state;
static bool started;
static uint32_t next_light;
static float smooth;

static uint8_t brightness(float lux)
{
    static const unsigned knots[]={0,50,200,500,1000,2000};
    static const unsigned values[]={15,30,50,70,85,100};
    for (unsigned i=1;i<6;i++) {
        if (lux<=knots[i]) {
            float t=(lux-knots[i-1])/(knots[i]-knots[i-1]);
            return (uint8_t)(values[i-1]+t*(values[i]-values[i-1])+0.5f);
        }
    }
    return 100;
}

static void sample_light(uint32_t now)
{
    if (!ap.initialized) {
        sensor_bus_t bus=board_sensor_bus();
        if (ap3216c_init(&ap,&bus)!=SENSOR_OK) goto offline;
    }
    ap3216c_sample_t sample;
    int rc=ap3216c_read(&ap,&sample);
    /* 红外溢出时 ALS 通道仍可用于亮度控制。 */
    if (rc!=SENSOR_OK && rc!=SENSOR_EOVERFLOW) goto offline;
    smooth=state.light_ok ? smooth+(sample.lux-smooth)*0.25f : sample.lux;
    uint8_t target=brightness(smooth);
    int delta=(int)target-state.target;
    if (!state.light_ok || delta>=3 || delta<=-3 || target==15 || target==100) state.target=target;
    state.light_ok=true;
    state.light_at=now;
    next_light+=AP3216C_SAMPLE_MS;
    if ((int32_t)(now-next_light)>=0) next_light=now+AP3216C_SAMPLE_MS;
    return;
offline:
    ap.initialized=false;
    state.light_ok=false;
    next_light=now+1000;
}

void environment_tick(uint32_t now)
{
    if (!started) {
        sht20_init(&sht,board_climate_bus(),now);
        next_light=now;
        started=true;
    }
    /* SHT20 转换期间不持锁。AP 复位需要等待，不能打断未完成的温湿度转换。 */
    if ((int32_t)(now-next_light)>=0 &&
        (ap.initialized || sht.phase==SHT_RESET || sht.phase==SHT_START)) {
        bool initializing=!ap.initialized;
        sample_light(now);
        if (initializing) {
            /* 初始化可能延时数百毫秒。下次用新时间戳发温湿度命令。 */
            publish_env(&state);
            return;
        }
    }
    sht20_sample_t value;
    sht20_status_t status=sht20_poll(&sht,now,&value);
    if (status==SHT_READY) {
        state.degrees=(int16_t)(value.celsius+(value.celsius<0 ? -0.5f : 0.5f));
        state.humidity=(uint8_t)(value.humidity+0.5f);
        state.climate_at=now;
        state.climate_ok=true;
    } else if (status!=SHT_WAIT || now-state.climate_at>2500U) state.climate_ok=false;
    publish_env(&state);
}
