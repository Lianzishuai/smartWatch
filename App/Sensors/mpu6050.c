/* MPU6050 计步。STM32 实时计步，主工程只读六轴寄存器。 */
#include "mpu6050.h"
#include <math.h>


enum {
    SMPLRT_DIV = 0x19, CONFIG = 0x1A, GYRO_CONFIG = 0x1B, ACCEL_CONFIG = 0x1C,
    FIFO_EN = 0x23, INT_ENABLE = 0x38, ACCEL_XOUT_H = 0x3B, USER_CTRL = 0x6A,
    PWR_MGMT_1 = 0x6B, PWR_MGMT_2 = 0x6C, WHO_AM_I = 0x75
};

static int write_byte(mpu6050_t *dev, uint8_t reg, uint8_t data)
{
    return dev->bus.write(dev->bus.ctx, dev->addr7, reg, &data, 1) ? SENSOR_EIO : SENSOR_OK;
}

int mpu6050_init(mpu6050_t *dev, const sensor_bus_t *bus, uint8_t addr7)
{
    if (!dev) return SENSOR_EINVAL;
    dev->accel_ready = false;
    if (!bus || !bus->read || !bus->write || !bus->delay_ms ||
        (addr7 != MPU6050_ADDR_HIGH && addr7 != MPU6050_ADDR_LOW)) return SENSOR_EINVAL;

    dev->bus = *bus;
    dev->addr7 = addr7;
    uint8_t id;
    if (bus->read(bus->ctx, addr7, WHO_AM_I, &id, 1)) return SENSOR_EIO;
    if (id != 0x68) return SENSOR_EID;  /* AD0 不改变 WHO_AM_I。 */

    /* Motion Driver 6.12 的 DMP 采样配置。低通开启，1000/(1+4) = 200 Hz。 */
    static const struct { uint8_t reg, value, delay; } init[] = {
        {PWR_MGMT_1, 0x80, 100}, {PWR_MGMT_1, 0x01, 0}, {PWR_MGMT_2, 0, 50},
        {INT_ENABLE, 0, 0}, {FIFO_EN, 0, 0}, {USER_CTRL, 0, 0},
        {GYRO_CONFIG, 0x18, 0}, {ACCEL_CONFIG, 0x00, 0}, /* ±2000 °/s，±2 g */
        {CONFIG, 0x02, 0}, {SMPLRT_DIV, 4, 0}
    };
    for (size_t i = 0; i < sizeof(init)/sizeof(init[0]); ++i) {
        if (write_byte(dev, init[i].reg, init[i].value)) return SENSOR_EIO;
        if (init[i].delay) bus->delay_ms(bus->ctx, init[i].delay);
    }
    dev->accel_ready = true;
    return SENSOR_OK;
}

static int16_t axis(const uint8_t *p)
{
    int32_t v = (int32_t)p[0] * 256 + p[1];
    return (int16_t)(v >= 32768 ? v - 65536 : v);
}

int mpu6050_read_accel(mpu6050_t *dev, mpu6050_accel_t *sample)
{
    if (!dev || !dev->accel_ready || !sample) return SENSOR_EINVAL;
    uint8_t raw[6];
    if (dev->bus.read(dev->bus.ctx, dev->addr7, ACCEL_XOUT_H, raw, sizeof(raw)))
        return SENSOR_EIO;
    *sample = (mpu6050_accel_t){axis(raw), axis(raw+2), axis(raw+4)};
    return SENSOR_OK;
}

/* 连读 0x3B～0x48，确保两组数据对应同一采样时刻。
 * 0～5 为加速度，跳过 6～7 的温度，8～13 为陀螺仪。全部高字节在前。 */
int mpu6050_read_motion(mpu6050_t *dev, mpu6050_motion_t *sample)
{
    if (!dev || !dev->accel_ready || !sample) return SENSOR_EINVAL;
    uint8_t raw[14];
    if (dev->bus.read(dev->bus.ctx, dev->addr7, ACCEL_XOUT_H, raw, sizeof(raw)))
        return SENSOR_EIO;
    *sample = (mpu6050_motion_t){
        .accel = {axis(raw), axis(raw+2), axis(raw+4)},
        .gyro = {axis(raw+8), axis(raw+10), axis(raw+12)}
    };
    return SENSOR_OK;
}

/* GYRO_CONFIG=0x18，灵敏度 16.4 LSB/(度/秒)。
 * 角速度乘 10 后取整，避免浮点打印，保留正负转向。 */
int mpu6050_deci_dps(int16_t raw)
{
    int32_t v = (int32_t)raw * 100;
    return (int)((v + (v < 0 ? -82 : 82)) / 164);
}

/* 单位为 0.01 米/秒²，正负对称四舍五入。 */
int mpu6050_centi_ms2(int16_t raw)
{
    int64_t v = (int64_t)raw * 980665;
    const int32_t scale = MPU6050_LSB_PER_G * 1000;
    return (int)((v + (v < 0 ? -scale/2 : scale/2)) / scale);
}

/* 50 Hz 软件计步。合加速度不依赖安装朝向，缓慢跟随重力和零偏。
 * 一次超过 0.055 g 的正峰必须回落才确认。拒绝尖刺、长时间抬高和重复震荡。 */
bool mpu6050_step_update(mpu6050_step_t *s, mpu6050_accel_t a, uint32_t now)
{
    if (!s) return false;
    float x = a.x, y = a.y, z = a.z;
    float g = sqrtf(x*x + y*y + z*z) / MPU6050_LSB_PER_G;
    uint32_t dt = now - s->previous_ms;
    if (!s->started || dt > 120U) {
        *s = (mpu6050_step_t){.gravity = g, .started = true, .previous_ms = now};
        return false;
    }
    if (!dt) return false;
    s->previous_ms = now;
    s->gravity += (g - s->gravity) * dt / (550.0f + dt);
    s->filtered += (g - s->gravity - s->filtered) * dt / (32.0f + dt);
    /* 必须有两个原始采样点支持这个峰，避免单点撞击经低通展宽后误报。 */
    if (g - s->gravity > 0.035f && s->active_samples < 2U) ++s->active_samples;
    if (!s->rising) {
        if (g - s->gravity <= 0.035f) s->active_samples = 0;
        if (s->filtered >= 0.055f && (!s->counted || now - s->last_step_ms >= 280U)) {
            s->rising = true;
            s->peak_ms = now;
        }
        return false;
    }
    if (s->filtered > 0.014f) return false;
    s->rising = false;
    uint32_t width = now - s->peak_ms;
    unsigned samples = s->active_samples;
    s->active_samples = 0;
    if (samples < 2U || width < 38U || width > 440U) return false;
    s->last_step_ms = s->peak_ms;
    s->counted = true;
    return true;
}
