#ifndef SHT20_H
#define SHT20_H

#include <stdint.h>

enum { SHT20_ADDR7 = 0x40 };
/* read3 返回 0 表示成功，1 表示转换未完成时的地址 NACK，负数表示总线故障。 */
typedef struct {
    void *ctx;
    int (*command)(void *ctx, uint8_t command);
    int (*read3)(void *ctx, uint8_t frame[3]);
} sht20_bus_t;

typedef struct {
    uint16_t raw_t, raw_rh;
    float celsius, humidity;
} sht20_sample_t;

typedef enum {
    SHT_WAIT, SHT_READY, SHT_ERROR_BUS, SHT_ERROR_TIMEOUT, SHT_ERROR_CRC, SHT_ERROR_TYPE
} sht20_status_t;

typedef struct {
    sht20_bus_t bus;
    enum { SHT_RESET, SHT_START, SHT_READ_T, SHT_READ_RH } phase;
    uint32_t next, cycle;
    uint16_t pending_t;
    unsigned tries;
} sht20_t;

/* 每次调用最多读一帧。只有返回 SHT_READY 才更新 out 中成对的温湿度值。 */
void sht20_init(sht20_t *dev, sht20_bus_t bus, uint32_t now);
sht20_status_t sht20_poll(sht20_t *dev, uint32_t now, sht20_sample_t *out);

#endif
