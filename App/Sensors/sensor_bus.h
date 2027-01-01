#ifndef SENSOR_BUS_H
#define SENSOR_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 三个模块共用的寄存器访问接口。addr7 始终是未左移的 7 位地址。
 * 回调同步等待结果。成功返回 0，失败或超时返回非 0，超时后不再访问调用方缓冲区。
 * 驱动复制此结构体，但 ctx 指向的对象须在驱动使用期间一直有效。
 * 本工程每个设备由固定任务提交请求，taskI2C 通过双优先级队列统一执行传输。 */
typedef struct {
    void *ctx;
    int (*read)(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *data, size_t len);
    int (*write)(void *ctx, uint8_t addr7, uint8_t reg, const uint8_t *data, size_t len);
    void (*delay_ms)(void *ctx, uint32_t ms);
} sensor_bus_t;

/* 对外返回值。数据是否可用于计算，还要查看各传感器的有效标志。 */
enum {
    SENSOR_OK        =  0,   /* 操作成功 */
    SENSOR_EINVAL    = -1,   /* 参数或状态不合法 */
    SENSOR_EIO       = -2,   /* I2C 传输失败 */
    SENSOR_EID       = -3,   /* 器件标识不匹配 */
    SENSOR_ENODATA   = -4,   /* 当前没有新数据 */
    SENSOR_EOVERFLOW = -5,   /* 数据溢出 */
    SENSOR_ETIMEOUT  = -6    /* 等待器件就绪超时 */
};

#endif
