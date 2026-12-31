#pragma once
#include <stdint.h>
#include <stdbool.h>

/* 对外发布的是采样结果，不共享驱动的工作缓冲区。时间戳均为单调毫秒。 */
typedef enum { IDLE, RUNNING, PAUSED, SUMMARY } RunState;
typedef enum { START, START_VIBRATE, PAUSE_RUN, RESUME_RUN, STOP_RUN, FINISH_RUN, REMEASURE, SYNC_TIME } WatchCmd;
typedef enum { MOTION_QUEUE, HEALTH_QUEUE, CLOCK_QUEUE, QUEUE_COUNT } WatchQueue;
typedef enum { NO_SENSOR, NO_FINGER, COLLECTING, CHECKING, UNSTABLE, SIGNAL_OK, SATURATED, RECHECK } HealthState;
typedef struct {
    uint32_t date, seconds, updated;
    bool valid, connected, syncing, failed, udp, rtc_error;
} ClockData;
typedef struct {
    RunState run;
    uint32_t today, session, elapsed, updated;
    bool online, motor;
} MotionData;
typedef struct {
    uint32_t updated;
    HealthState state;
    uint8_t pulse, oxygen; /* 0 表示无有效读数 */
    int8_t wave[46];
} HealthData;
typedef struct {
    uint32_t climate_at, light_at;
    int16_t degrees;
    uint8_t humidity, target;
    bool climate_ok, light_ok;
} EnvData;
typedef struct {
    ClockData clock;
    MotionData motion;
    HealthData health;
    EnvData env;
} watch_data_t;

void watch_data_init(void);
void watch_snapshot(watch_data_t *out);
void publish_clock(const ClockData *v);
void publish_motion(const MotionData *v);
void publish_health(const HealthData *v);
void publish_env(const EnvData *v);
bool watch_request(WatchCmd cmd);
bool watch_next(WatchQueue q, WatchCmd *cmd);
