#ifndef MAX30102_H
#define MAX30102_H

#include "sensor_bus.h"
#include "maxim_algorithm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 每组为一次红光和一次红外转换。每秒 100 组，首窗 5 秒，此后每秒更新。 */
enum {
    MAX30102_ADDR7 = 0x57,
    MAX30102_SAMPLE_HZ = MAXIM_RD117_FS,
    MAX30102_WINDOW_SAMPLES = MAXIM_RD117_SAMPLES
};

typedef struct {
    sensor_bus_t bus;
    bool ready;
} max30102_t;

typedef struct {
    uint32_t red;  /* FIFO 第一个时隙，18 位原始 ADC 码 */
    uint32_t ir;   /* FIFO 第二个时隙，18 位原始 ADC 码 */
} max30102_sample_t;

typedef struct {
    float heart_rate_bpm;
    float spo2_percent;
    bool heart_rate_valid;
    bool spo2_valid;
} max30102_result_t;

/* 验证器件、复位并开始连续采样，要求总线提供 delay_ms。 */
int max30102_init(max30102_t *dev, const sensor_bus_t *bus);

/* 本工程每 40 ms 调用。capacity 和 *count 的单位都是样本组，成功时返回实际组数。
 * SENSOR_ENODATA 表示暂时无新数据。SENSOR_EOVERFLOW 已清空 FIFO，丢弃旧窗。
 * SENSOR_EIO 可能已损失部分字节，丢弃旧窗并重新初始化。 */
int max30102_read_fifo(max30102_t *dev, max30102_sample_t *samples,
                       size_t capacity, size_t *count);

/* Maxim RD117_MBED，100 Hz × 5 秒，每秒前移 100 组。禁止并发调用。
 * 使用静态数组分离红外和红光，保留现有 float 接口，实际为整数 BPM 和整数百分比。
 * 每个窗口必须含 500 组连续数据。先检查返回值，再分别检查两个 valid 标志。
 * 出错时不向上层传递参考算法的 -999。仅用于工程验证，未针对本板光路标定。 */
int max30102_estimate(const max30102_sample_t *samples, size_t count,
                      max30102_result_t *result);

/* 每个传感器单独维护历史。无效窗口、手指离开或数据中断后清空。 */
typedef struct {
    unsigned percent[3];
    unsigned used;
} max30102_history_t;

bool max30102_stable_spo2(max30102_history_t *history, max30102_result_t *result);

#ifdef __cplusplus
}
#endif

#endif
