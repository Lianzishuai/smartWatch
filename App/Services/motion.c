#include "watch_services.h"
#include "mpu6050.h"

static mpu6050_t imu;
static mpu6050_step_t detector;
static MotionData state;
static uint32_t day, last_tick, retry_at, motor_start;
static bool retry, masking;

/* 绝对日历只用于跨日。运动计时使用单调时钟，校时跳变不改变运动时长。 */
static void update_date(void)
{
    watch_data_t snapshot;
    watch_snapshot(&snapshot);
    if (!snapshot.clock.valid || day==snapshot.clock.date) return;
    uint32_t restored=0;
    if (day==0) {
        /* 首次获得有效日期时，保留等待联网期间的步数。 */
        if (board_read_steps(snapshot.clock.date,&restored)) state.today+=restored;
    } else state.today=0;
    day=snapshot.clock.date;
    board_save_steps(day,state.today);
}

static void handle(WatchCmd cmd, uint32_t now)
{
    if (state.run==IDLE && (cmd==START || cmd==START_VIBRATE)) {
        state.elapsed=state.session=0;
        state.run=RUNNING;
        if (cmd==START_VIBRATE && board_vibrate()) {
            motor_start=now;
            masking=true;
            state.motor=true;
            detector=(mpu6050_step_t){0};
        }
    } else if (cmd==PAUSE_RUN && state.run==RUNNING) state.run=PAUSED;
    else if (cmd==RESUME_RUN && state.run==PAUSED) state.run=RUNNING;
    else if (cmd==STOP_RUN && (state.run==RUNNING || state.run==PAUSED)) state.run=SUMMARY;
    else if (cmd==FINISH_RUN && state.run==SUMMARY) state.run=IDLE;
}

void motion_tick(uint32_t now)
{
    uint32_t dt=now-last_tick;
    last_tick=now;
    update_date();
    if (state.run==RUNNING) {
        const uint32_t limit=359999999U;
        state.elapsed+=dt<limit-state.elapsed ? dt : limit-state.elapsed;
    }
    WatchCmd cmd;
    while (watch_next(MOTION_QUEUE,&cmd)) handle(cmd,now);
    if (masking && now-motor_start>=200) state.motor=false;
    if (masking && now-motor_start>=300) masking=false; /* 马达停转后再留 100 ms 余量 */

    if (!state.online && (!retry || (int32_t)(now-retry_at)>=0)) {
        sensor_bus_t bus=board_sensor_bus();
        state.online=mpu6050_init(&imu,&bus,MPU6050_ADDR_HIGH)==SENSOR_OK ||
                     mpu6050_init(&imu,&bus,MPU6050_ADDR_LOW)==SENSOR_OK;
        retry=true;
        retry_at=now+1000;
        detector=(mpu6050_step_t){0};
    }
    if (state.online) {
        mpu6050_motion_t m;
        if (mpu6050_read_motion(&imu,&m)!=SENSOR_OK) {
            state.online=false;
            retry_at=now+1000;
        } else {
            state.updated=now;
            if (!masking && mpu6050_step_update(&detector,m.accel,now)) {
                ++state.today;
                if (state.run==RUNNING) ++state.session;
                if (day) board_save_steps(day,state.today);
            }
        }
    }
    publish_motion(&state);
}
