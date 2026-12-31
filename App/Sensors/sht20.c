/* Sensirion AG, SHT2x Sample Code V1.2, SHT2x.c (MST)。原厂出处与改动见 README。
 * 移植 MeasurePoll、CheckCrc、CalcTemperatureC 和 CalcRH。总线改用回调，
 * 在主循环中分次轮询，不占住 LCD 刷新。 */
#include "sht20.h"
#include <stdbool.h>

enum { SOFT_RESET = 0xFE, TRIG_T = 0xF3, TRIG_RH = 0xF5 };

/* 初值为零，多项式 x^8+x^5+x^4+1。包括状态位的两个字节都参与计算。 */
static bool SHT2x_CheckCrc(const uint8_t data[3])
{
    uint8_t crc = 0;
    for (unsigned i = 0; i < 2; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80U) ? 0x131U : 0U));
    }
    return crc == data[2];
}

static float SHT2x_CalcTemperatureC(uint16_t raw)
{
    return -46.85f + 175.72f * raw / 65536.0f;
}

static float SHT2x_CalcRH(uint16_t raw)
{
    float rh = -6.0f + 125.0f * raw / 65536.0f;
    return rh < 0.0f ? 0.0f : rh > 100.0f ? 100.0f : rh;
}

void sht20_init(sht20_t *dev, sht20_bus_t bus, uint32_t now)
{
    *dev = (sht20_t){ .bus = bus, .phase = SHT_RESET, .next = now };
}

static sht20_status_t retry(sht20_t *dev, uint32_t now, sht20_status_t error)
{
    dev->phase = SHT_RESET;
    dev->next = now + 1000U;
    return error;
}

sht20_status_t sht20_poll(sht20_t *dev, uint32_t now, sht20_sample_t *out)
{
    if (!dev || !out || !dev->bus.command || !dev->bus.read3) return SHT_ERROR_BUS;
    if ((int32_t)(now - dev->next) < 0) return SHT_WAIT;
    void *ctx = dev->bus.ctx;
    if (dev->phase == SHT_RESET) {
        if (dev->bus.command(ctx, SOFT_RESET)) return retry(dev, now, SHT_ERROR_BUS);
        dev->next = now + 20U;
        dev->phase = SHT_START;
        return SHT_WAIT;
    }
    if (dev->phase == SHT_START) {
        if (dev->bus.command(ctx, TRIG_T)) return retry(dev, now, SHT_ERROR_BUS);
        dev->phase = SHT_READ_T;
        dev->cycle = now;
        dev->tries = 0;
        dev->next = now + 10U;
        return SHT_WAIT;
    }

    /* No Hold 模式下转换中的芯片不会应答读地址，每 10 ms 查询一次。 */
    uint8_t frame[3];
    int rc = dev->bus.read3(ctx, frame);
    if (rc == 1) {
        if (++dev->tries >= 20U) return retry(dev, now, SHT_ERROR_TIMEOUT);
        dev->next = now + 10U;
        return SHT_WAIT;
    }
    if (rc) return retry(dev, now, SHT_ERROR_BUS);
    if (!SHT2x_CheckCrc(frame)) return retry(dev, now, SHT_ERROR_CRC);
    bool humidity = dev->phase == SHT_READ_RH;
    if (((frame[1] & 2U) != 0U) != humidity) return retry(dev, now, SHT_ERROR_TYPE);
    uint16_t raw = ((uint16_t)frame[0] << 8) | (frame[1] & 0xFCU);
    if (!humidity) {
        dev->pending_t = raw;
        if (dev->bus.command(ctx, TRIG_RH)) return retry(dev, now, SHT_ERROR_BUS);
        dev->phase = SHT_READ_RH;
        dev->tries = 0;
        dev->next = now + 10U;
        return SHT_WAIT;
    }
    *out = (sht20_sample_t){ dev->pending_t, raw,
                             SHT2x_CalcTemperatureC(dev->pending_t), SHT2x_CalcRH(raw) };
    dev->phase = SHT_START;
    dev->next = dev->cycle + 1000U;
    return SHT_READY;
}
