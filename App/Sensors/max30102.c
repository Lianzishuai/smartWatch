/* MAX30102 双通道采样与 Maxim MAXREFDES117 算法适配。无需 STM32 HAL 或 RTOS。
 * 参考本地 MAX30102 数据手册第 10~21、29 页和 Maxim UG6409 第 6、19、30~31 页。
 * 定义 SENSOR_UNIT_TEST 可在电脑上运行本文件末尾的模拟测试。 */
#include "max30102.h"

enum {
    REG_INT_STATUS = 0x00, REG_INT_ENABLE = 0x02,
    REG_WR_PTR = 0x04, REG_OVF = 0x05, REG_RD_PTR = 0x06, REG_FIFO = 0x07,
    REG_FIFO_CFG = 0x08, REG_MODE = 0x09, REG_SPO2_CFG = 0x0A,
    REG_LED_RED = 0x0C, REG_LED_IR = 0x0D, REG_SLOT12 = 0x11, REG_SLOT34 = 0x12,
    REG_PART_ID = 0xFF, PART_ID = 0x15,
    FLAG_FULL = 0x80, FLAG_AMBIENT_OVF = 0x20, FLAG_POWER = 0x01,
    MODE_RESET = 0x40, MODE_SHUTDOWN = 0x80, MODE_MULTI_LED = 0x07,
    PTR_MASK = 31, FIFO_DEPTH = 32, SAMPLE_BYTES = 6,
    ADC_MAX = 0x3FFFF
};

static int read_reg(max30102_t *dev, uint8_t reg, uint8_t *data, size_t len)
{
    if (dev->bus.read(dev->bus.ctx, MAX30102_ADDR7, reg, data, len) != 0) {
        dev->ready = false;
        return SENSOR_EIO;
    }
    return SENSOR_OK;
}

static int write_reg(max30102_t *dev, uint8_t reg, uint8_t value)
{
    if (dev->bus.write(dev->bus.ctx, MAX30102_ADDR7, reg, &value, 1) != 0) {
        dev->ready = false;
        return SENSOR_EIO;
    }
    return SENSOR_OK;
}

/* 停止转换后清零三个 FIFO 寄存器，防止清理中途混入下一组数据。 */
static int restart_fifo(max30102_t *dev)
{
    uint8_t ignored;
    if (write_reg(dev, REG_MODE, MODE_SHUTDOWN | MODE_MULTI_LED) ||
        write_reg(dev, REG_WR_PTR, 0) || write_reg(dev, REG_OVF, 0) ||
        write_reg(dev, REG_RD_PTR, 0) || read_reg(dev, REG_INT_STATUS, &ignored, 1) ||
        write_reg(dev, REG_MODE, MODE_MULTI_LED)) {
        return SENSOR_EIO;
    }
    return SENSOR_OK;
}

int max30102_init(max30102_t *dev, const sensor_bus_t *bus)
{
    uint8_t id, mode;
    if (!dev) return SENSOR_EINVAL;
    dev->ready = false;
    if (!bus || !bus->read || !bus->write || !bus->delay_ms) {
        return SENSOR_EINVAL;
    }
    dev->bus = *bus;
    if (read_reg(dev, REG_PART_ID, &id, 1)) return SENSOR_EIO;
    if (id != PART_ID) return SENSOR_EID;
    if (write_reg(dev, REG_MODE, MODE_RESET)) return SENSOR_EIO;

    /* RESET 由器件自行清零，设置超时以免故障器件卡住采集任务。 */
    for (unsigned int i = 0; i < 20; ++i) {
        dev->bus.delay_ms(dev->bus.ctx, 1);
        if (read_reg(dev, REG_MODE, &mode, 1)) return SENSOR_EIO;
        if (!(mode & MODE_RESET)) break;
    }
    if (mode & MODE_RESET) return SENSOR_ETIMEOUT;

    /* FIFO 每四次硬件平均、不覆盖，满 32 组时置 A_FULL。
     * 0x2F 对应量程 4096 nA、400 组/秒（平均后输出 100 组/秒）、脉宽 411 us、18 位 ADC。
     * 两路 LED 初值 0x32 约 10 mA，移植时按光路调整，避免饱和。
     * 按表 9 明确指定 SLOT1=红光、SLOT2=红外，SLOT3、4 关闭。 */
    if (write_reg(dev, REG_INT_ENABLE, FLAG_FULL | FLAG_AMBIENT_OVF) ||
        write_reg(dev, REG_FIFO_CFG, 0x40) || write_reg(dev, REG_SPO2_CFG, 0x2F) ||
        write_reg(dev, REG_LED_RED, 0x32) || write_reg(dev, REG_LED_IR, 0x32) ||
        write_reg(dev, REG_SLOT12, 0x21) || write_reg(dev, REG_SLOT34, 0) ||
        restart_fifo(dev)) {
        return SENSOR_EIO;
    }
    dev->ready = true;
    return SENSOR_OK;
}

static uint32_t decode_adc(const uint8_t *p)
{
    return ((uint32_t)(p[0] & 3U) << 16) | ((uint32_t)p[1] << 8) | p[2];
}

int max30102_read_fifo(max30102_t *dev, max30102_sample_t *samples,
                       size_t capacity, size_t *count)
{
    uint8_t status[REG_RD_PTR + 1];
    uint8_t data[FIFO_DEPTH * SAMPLE_BYTES];
    if (!count) return SENSOR_EINVAL;
    *count = 0;
    if (!dev || !dev->ready || !samples || !capacity) return SENSOR_EINVAL;
    /* 0x00~0x06 顺序读出状态和指针，避开弹出样本的 0x07。
     * 读取样本后溢出计数会自动清零，因此判断丢样必须在读 FIFO 前。 */
    if (read_reg(dev, REG_INT_STATUS, status, sizeof(status))) return SENSOR_EIO;
    if (status[0] & FLAG_POWER) { /* 曾掉电，寄存器可能已经恢复默认值 */
        dev->ready = false;
        return SENSOR_EIO;
    }
    if ((status[0] & (FLAG_FULL | FLAG_AMBIENT_OVF)) || (status[REG_OVF] & PTR_MASK)) {
        /* 指针相同既可能为空也可能已满。对满载或环境光溢出保守丢窗。 */
        return restart_fifo(dev) == SENSOR_OK ? SENSOR_EOVERFLOW : SENSOR_EIO;
    }
    size_t n = (status[REG_WR_PTR] + FIFO_DEPTH - status[REG_RD_PTR]) & PTR_MASK;
    if (!n) return SENSOR_ENODATA;
    if (n > capacity) n = capacity;
    /* 单次连续读取完整的 6*n 字节。FIFO 地址保持 0x07，读指针由器件推进。 */
    if (read_reg(dev, REG_FIFO, data, n * SAMPLE_BYTES)) return SENSOR_EIO;
    for (size_t i = 0; i < n; ++i) {
        samples[i].red = decode_adc(&data[i * SAMPLE_BYTES]);
        samples[i].ir = decode_adc(&data[i * SAMPLE_BYTES + 3]);
    }
    *count = n;
    return SENSOR_OK;
}

/* 下列质量门限是本板测试策略，独立于 Maxim 查表。4 点均值间隔 100 ms
 * 做差，滤掉慢变背景。心率要求相邻周期相似，血氧还要求双通道同步。
 * 平方能量用 float，避免 18 位码值相乘的 32 位整数溢出。 */
static float pulse_delta(const uint32_t *v, unsigned i)
{
    int32_t sum = 0;
    for (unsigned k = 0; k < 4; ++k) sum += (int32_t)v[i+k+10] - (int32_t)v[i+k];
    return sum * 0.25f;
}

static bool pulse_quality(const uint32_t *ir, const uint32_t *red, unsigned bpm, bool *red_ok)
{
    unsigned lag = (6000U + bpm/2U)/bpm;
    float ii=0, rr=0, ri=0, early=0, late=0, periodic=0, peak=0;
    uint32_t dc_sum = 0;
    const unsigned n = MAX30102_WINDOW_SAMPLES - 13U;
    for (unsigned i = 0; i < n; ++i) {
        float x = pulse_delta(ir,i), y = pulse_delta(red,i);
        ii += x*x;
        rr += y*y;
        ri += x*y;
        dc_sum += ir[i];
        if (x*x > peak) peak = x*x;
        if (i >= lag) {
            float z = pulse_delta(ir, i-lag);
            early += z*z;
            late += x*x;
            periodic += x*z;
        }
    }
    /* 抑制近乎平直、瞬时强突变、与估算心率不匹配的信号。 */
    float floor = ((float)dc_sum/n)*0.00025f;
    if (ii < n*floor*floor || peak*n > 36.0f*ii || periodic <= 0 ||
        periodic*periodic < 0.16f*early*late) return false;
    if (ri <= 0 || ri*ri < 0.64f*ii*rr) *red_ok = false;
    return true;
}

/* 最近连续三窗的极差最多 4 个百分点。窗口不通过时不展示过期数字。 */
bool max30102_stable_spo2(max30102_history_t *history, max30102_result_t *result)
{
    if (!history || !result) return false;
    if (!result->spo2_valid || !result->heart_rate_valid) {
        history->used = 0;
    } else {
        unsigned *p = history->percent;
        p[2] = p[1]; p[1] = p[0]; p[0] = (unsigned)result->spo2_percent;
        if (history->used < 3) ++history->used;
        if (history->used == 3) {
            unsigned low = p[0], high = p[0];
            for (unsigned i=1; i<3; ++i) {
                if (p[i] < low) low = p[i];
                if (p[i] > high) high = p[i];
            }
            if (high-low <= 4U) {
                result->spo2_percent = (float)(p[0]+p[1]+p[2]-low-high);
                return true;
            }
        }
    }
    result->spo2_valid = false;
    result->spo2_percent = 0;
    return false;
}

/* 保留原有交错样本接口。Maxim 要求两条独立的采样序列，红外参数在前。
 * 静态缓冲区避免在 Cortex-M33 的栈上分配 4000 字节。整个估算接口仅限单任务调用。 */
int max30102_estimate(const max30102_sample_t *samples, size_t count,
                      max30102_result_t *result)
{
    static uint32_t ir[MAX30102_WINDOW_SAMPLES], red[MAX30102_WINDOW_SAMPLES];
    int32_t bpm, spo2;
    int8_t hr_valid, spo2_valid;
    bool red_ok = true;

    if (!result) return SENSOR_EINVAL;
    *result = (max30102_result_t){0};
    if (!samples || count != MAX30102_WINDOW_SAMPLES) return SENSOR_EINVAL;

    for (size_t i = 0; i < count; ++i) {
        ir[i] = samples[i].ir;
        red[i] = samples[i].red;
        if (ir[i] > ADC_MAX || red[i] > ADC_MAX) return SENSOR_EINVAL;
        if (ir[i] < 5000U || ir[i] == ADC_MAX) return SENSOR_ENODATA;
        if (red[i] < 5000U || red[i] == ADC_MAX) red_ok = false;
    }

    maxim_heart_rate_and_oxygen_saturation(ir, (int32_t)count, red,
                                          &spo2, &spo2_valid, &bpm, &hr_valid);

    /* 以下限制只用于本板显示。参考算法本身仍返回原始结果和独立有效位。 */
    if (!hr_valid || bpm < 40 || bpm > 200) return SENSOR_ENODATA;
    if (!pulse_quality(ir, red, (unsigned)bpm, &red_ok)) return SENSOR_ENODATA;
    result->heart_rate_bpm = (float)bpm;
    result->heart_rate_valid = true;
    if (red_ok && spo2_valid && spo2 > 0 && spo2 <= 100) {
        result->spo2_percent = (float)spo2;
        result->spo2_valid = true;
    }
    return SENSOR_OK;
}
