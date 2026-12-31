/* AP3216C 环境光、接近、红外三通道驱动，依据随板手册 Rev0.86。
 * 仅在电脑端独立测试时定义 SENSOR_UNIT_TEST，移植时不带此宏。 */
#include "ap3216c.h"
#include "distance_model.h"
#include <math.h>

enum {
    REG_SYSTEM = 0x00,
    REG_IR_LOW = 0x0A,
    REG_ALS_CFG = 0x10,
    REG_PS_LOW_L = 0x2A,
    REG_PS_HIGH_L = 0x2C,
    MODE_RESET = 0x04,
    MODE_CONTINUOUS = 0x03
};

/* 第 18 页 ALS 寄存器章节与第 5 页规格表存在差异。这里使用第 18 页公式
 * 及其逐档系数，保留 als_raw 供实物校准，尤其要考虑表盖透光率。 */
static const float lux_per_count[] = { 0.35f, 0.0788f, 0.0197f, 0.0049f };

static int write_reg(const sensor_bus_t *bus, uint8_t reg, uint8_t value)
{
    return bus->write(bus->ctx, AP3216C_ADDR7, reg, &value, 1);
}

/* 第 27 页的阈值编码与 PS 采样值编码不同，阈值低字节仅含两个有效位。 */
static int write_threshold(const sensor_bus_t *bus, uint8_t reg, uint16_t value)
{
    if (write_reg(bus, reg, (uint8_t)(value & 0x03u)) != 0) return SENSOR_EIO;
    return write_reg(bus, reg + 1u, (uint8_t)(value >> 2)) == 0 ? SENSOR_OK : SENSOR_EIO;
}

int ap3216c_init_with_config(ap3216c_t *dev, const sensor_bus_t *bus,
                             ap3216c_range_t range, uint16_t ps_low, uint16_t ps_high)
{
    uint8_t mode;
    if (!dev || !bus || !bus->read || !bus->write || !bus->delay_ms ||
        (unsigned)range > AP3216C_RANGE_4 || ps_low > ps_high || ps_high > 1023u) {
        return SENSOR_EINVAL;
    }

    /* 一旦开始复位就丢弃旧配置的有效性，避免部分初始化后继续按旧量程换算。 */
    dev->initialized = false;
    if (write_reg(bus, REG_SYSTEM, MODE_RESET) != 0) return SENSOR_EIO;
    bus->delay_ms(bus->ctx, 15);  /* 第 14 页规定复位后至少 10 ms 内不能访问芯片。 */

    if (write_reg(bus, REG_ALS_CFG, (uint8_t)(range << 4)) != 0 ||
        write_threshold(bus, REG_PS_LOW_L, ps_low) != SENSOR_OK ||
        write_threshold(bus, REG_PS_HIGH_L, ps_high) != SENSOR_OK ||
        write_reg(bus, REG_SYSTEM, MODE_CONTINUOUS) != 0) {
        return SENSOR_EIO;
    }

    /* 保留默认 PS 迟滞模式与两次转换的中断滤波，首次读取前等两轮转换。 */
    bus->delay_ms(bus->ctx, 2u * AP3216C_SAMPLE_MS);
    if (bus->read(bus->ctx, AP3216C_ADDR7, REG_SYSTEM, &mode, 1) != 0 ||
        (mode & 0x07u) != MODE_CONTINUOUS) {
        return SENSOR_EIO;
    }
    dev->bus = *bus;
    dev->range = range;
    dev->initialized = true;
    return SENSOR_OK;
}

int ap3216c_init(ap3216c_t *dev, const sensor_bus_t *bus)
{
    return ap3216c_init_with_config(dev, bus, AP3216C_RANGE_1, 512, 512);
}

int ap3216c_read(const ap3216c_t *dev, ap3216c_sample_t *out)
{
    uint8_t data[6];
    ap3216c_sample_t sample = {0};
    if (!dev || !dev->initialized || !dev->bus.read || !out ||
        (unsigned)dev->range > AP3216C_RANGE_4) return SENSOR_EINVAL;

    /* 第 9、16、17 页：逐寄存器寻址。每对先读低位锁存高位，再读高位，
     * 不假定芯片支持连续地址自增。默认读 0x0D、0x0F 还会清相应中断。 */
    for (uint8_t i = 0; i < sizeof(data); ++i) {
        if (dev->bus.read(dev->bus.ctx, AP3216C_ADDR7, REG_IR_LOW + i, &data[i], 1) != 0) {
            return SENSOR_EIO;
        }
    }
    sample.als_raw = ((uint16_t)data[3] << 8) | data[2];
    sample.lux = sample.als_raw * lux_per_count[dev->range];
    sample.als_saturated = sample.als_raw == UINT16_MAX;

    /* 第 12 页：强光会令 IR、PS 和 OBJ 一起失效，不能将失效误报为离开。
     * IR_LOW 的 bit7、PS_LOW 或 PS_HIGH 的 bit6 任一置位都丢弃这两路。 */
    if ((data[0] & 0x80u) || ((data[4] | data[5]) & 0x40u)) {
        *out = sample;
        return SENSOR_EOVERFLOW;
    }
    sample.ir_raw = ((uint16_t)data[1] << 2) | (data[0] & 0x03u);
    sample.ps_raw = ((uint16_t)(data[5] & 0x3Fu) << 4) | (data[4] & 0x0Fu);
    sample.near_object = (data[4] & 0x80u) != 0;  /* PS 低、高字节都含 OBJ。 */
    sample.ir_ps_valid = true;
    *out = sample;
    return SENSOR_OK;
}

/* 手册第 21、22 页。保持积分时间 1T、两次中断滤波和单脉冲。
 * 低档先降低发射电流，高档只改变接收增益，最大发射电流不超过复位配置。 */
int ap3216c_set_sensitivity(ap3216c_t *dev, unsigned level)
{
    static const uint8_t setting[][2] = {
        {0x01,0x10}, {0x01,0x11}, {0x01,0x12}, {0x01,0x13},
        {0x05,0x13}, {0x09,0x13}, {0x0D,0x13}
    };
    if (!dev || !dev->initialized || level > AP3216C_PS_MAX) return SENSOR_EINVAL;
    if (write_reg(&dev->bus, 0x20, setting[level][0]) ||
        write_reg(&dev->bus, 0x21, setting[level][1])) {
        dev->initialized = false;
        return SENSOR_EIO;
    }
    return SENSOR_OK;
}

/* 不使用通用的 PS→厘米比例。只在当前目标的标定区间内分段线性插值。 */
static bool valid_point(const ap3216c_cal_t *cal, unsigned i, uint16_t v)
{
    return v > 0 && v < 1023 && (i == 0 || v + 4U <= cal->ps[i-1]);
}

bool ap3216c_cal_add(ap3216c_cal_t *cal, const uint16_t samples[7])
{
    if (!cal || !samples || cal->count >= 3) return false;
    uint16_t a[7];
    for (unsigned i = 0; i < 7; ++i) {
        unsigned j = i;
        while (j && a[j-1] > samples[i]) { a[j] = a[j-1]; --j; }
        a[j] = samples[i];
    }
    /* 去掉两端各一个异常值，剩下五个应稳定，且中位码值随距离递减。 */
    if (a[5] - a[1] > 3 + a[3]/16 || !valid_point(cal, cal->count, a[3])) return false;
    cal->ps[cal->count++] = a[3];
    return true;
}

ap3216c_distance_t ap3216c_distance_mm(const ap3216c_cal_t *cal, uint16_t ps, unsigned *mm)
{
    if (!mm || !cal || cal->count != 3 || ps > 1023) return AP_DISTANCE_UNSET;
    for (unsigned i = 0; i < 3; ++i)
        if (!valid_point(cal, i, cal->ps[i])) return AP_DISTANCE_UNSET;
    if (ps > cal->ps[0]) return AP_DISTANCE_NEAR;
    if (ps < cal->ps[2]) return AP_DISTANCE_FAR;
    unsigned i = ps >= cal->ps[1] ? 0 : 1;
    unsigned span = cal->ps[i] - cal->ps[i+1];
    *mm = 20U * (i+1) + (20U*(cal->ps[i]-ps) + span/2U)/span;
    return AP_DISTANCE_OK;
}

/* 经验回归，p 是滤波后的接近值。先排除零、弱信号和饱和，避免除零或虚假远距。
 * 逆平方根项描述反射强度的主要变化，二次项修正强反射端的偏差。
 * 离线拟合见 fit_distance.py。此函数只计算距离，不动态改变增益。 */
ap3216c_estimate_t ap3216c_estimate_mm(uint16_t ps, unsigned *mm)
{
    if (!mm || ps > 1023) return AP_CM_INVALID;
    if (ps < AP_MODEL_MIN_PS) return AP_CM_WEAK;
    if (ps == 1023) return AP_CM_SATURATED;

    const float p = (float)ps;
    const float x = p / 1000.0f;
    const float model_cm = AP_MODEL_A + AP_MODEL_B / sqrtf(p) + AP_MODEL_C * x * x;
    /* 先修正距离再统一取整，LCD 与串口共用同一结果。 */
    const float cm = model_cm / AP3216C_DISTANCE_DIVISOR;
    if (!(cm > 0.0f && cm < 6553.5f)) return AP_CM_INVALID;
    *mm = (unsigned)(cm * 10.0f + 0.5f);
    return (ps < AP_FIT_MIN_PS || ps > AP_FIT_MAX_PS) ? AP_CM_EXTRAPOLATED : AP_CM_FIT;
}
