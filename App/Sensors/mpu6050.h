#ifndef MPU6050_H
#define MPU6050_H

#include "sensor_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MPU6050_ADDR_LOW  0x68u
#define MPU6050_ADDR_HIGH 0x69u
#define MPU6050_LSB_PER_G 16384   /* 本板加速度量程为 ±2 g。 */

typedef struct {
    int16_t x, y, z;
} mpu6050_accel_t;

/* 同一次连续读取的六轴原始值，保留传感器自身的坐标顺序。 */
typedef struct {
    mpu6050_accel_t accel;
    struct { int16_t x, y, z; } gyro;
} mpu6050_motion_t;

typedef struct {
    sensor_bus_t bus;
    uint8_t addr7;
    bool accel_ready;   /* 六轴寄存器已配置 */
} mpu6050_t;

/* 复位并启用六轴寄存器。 */
int mpu6050_init(mpu6050_t *dev, const sensor_bus_t *bus, uint8_t addr7);
/* 三轴数据既用于实时计步，也用于检查传感器。 */
int mpu6050_read_accel(mpu6050_t *dev, mpu6050_accel_t *sample);

/* 一次 I²C 事务读取加速度和角速度。失败时不修改输出。 */
int mpu6050_read_motion(mpu6050_t *dev, mpu6050_motion_t *sample);
/* ±2000 度/秒量程，返回值为 0.1 度/秒的整数倍。 */
int mpu6050_deci_dps(int16_t raw);

/* 每个设备各有一份状态。首次使用或通信恢复时清零，累计步数由调用方保存。 */
typedef struct {
    float gravity, filtered;
    uint32_t previous_ms, peak_ms, last_step_ms;
    unsigned active_samples;
    bool started, rising, counted;
} mpu6050_step_t;

/* 每 20 ms 输入一次三轴快照，完整的起落只返回一次 true。 */
bool mpu6050_step_update(mpu6050_step_t *s, mpu6050_accel_t a, uint32_t now);
int mpu6050_centi_ms2(int16_t raw);

#ifdef __cplusplus
}
#endif
#endif
