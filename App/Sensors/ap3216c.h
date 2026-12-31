#ifndef AP3216C_H
#define AP3216C_H

#include "sensor_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/* I²C 地址不含读写位。三通道连续转换典型周期 112.5 ms，建议每 125 ms 读取。 */
enum { AP3216C_ADDR7 = 0x1E, AP3216C_SAMPLE_MS = 125 };

/* 对应 ALS 配置寄存器 0x10 的位 5:4。量程越小，弱光分辨率越高。 */
typedef enum {
    AP3216C_RANGE_1 = 0,  /* 最宽，复位默认 */
    AP3216C_RANGE_2,
    AP3216C_RANGE_3,
    AP3216C_RANGE_4
} ap3216c_range_t;

typedef struct {
    sensor_bus_t bus;
    ap3216c_range_t range;
    bool initialized;
} ap3216c_t;

typedef struct {
    uint16_t als_raw;    /* 环境光 ADC，0～65535 */
    float lux;           /* 未做透光率标定的照度估算值 */
    bool als_saturated;  /* 满码时只能判断亮度已到量程上限 */
    bool ir_ps_valid;    /* false 时下列三项均不可用 */
    uint16_t ir_raw;     /* 环境红外强度，0～1023 */
    uint16_t ps_raw;     /* 接近感应强度，0～1023，不能直接当作厘米 */
    bool near_object;    /* 硬件 OBJ 标志，true 表示靠近 */
} ap3216c_sample_t;

/* 同步复位并启动三通道，初始化中包含 15 ms + 250 ms 等待。
 * 默认使用量程 1，接近上下阈值均为芯片复位值 512。 */
int ap3216c_init(ap3216c_t *dev, const sensor_bus_t *bus);

/* 接近值低于 ps_low 时离开，高于 ps_high 时靠近。两个阈值之间为迟滞区。
 * 要求 0 <= ps_low <= ps_high <= 1023，实际阈值需用装好外壳的设备标定。 */
int ap3216c_init_with_config(ap3216c_t *dev, const sensor_bus_t *bus,
                             ap3216c_range_t range, uint16_t ps_low, uint16_t ps_high);

/* 立即读取最近一次结果，不在内部等待下一次转换。请串行访问同一器件。
 * SENSOR_OK 返回三个通道。SENSOR_EOVERFLOW 时只使用环境光数据。
 * 其他错误不修改 *out，调用方应跳过本次显示更新。 */
int ap3216c_read(const ap3216c_t *dev, ap3216c_sample_t *out);

/* 使用回归系数时，保持标定时的灵敏度。更改后至少等待两轮采样。 */
enum { AP3216C_PS_DEFAULT = 4, AP3216C_PS_MAX = 6 };
int ap3216c_set_sensitivity(ap3216c_t *dev, unsigned level);

/* 对同一反射目标，在距感应窗 2、4、6 厘米处依次记录接近码值。 */
typedef struct {
    uint16_t ps[3];
    unsigned count;
} ap3216c_cal_t;

typedef enum {
    AP_DISTANCE_UNSET, AP_DISTANCE_NEAR, AP_DISTANCE_FAR, AP_DISTANCE_OK
} ap3216c_distance_t;

/* 回归结果在取整前除以该系数。若改用本板实测距离重新拟合，请恢复为 1.0f。 */
#define AP3216C_DISTANCE_DIVISOR 2.3f

/* 当前演示程序使用的回归模型。外推表示超出参考样本，不能保证精度。
 * 只有 AP_CM_FIT、AP_CM_EXTRAPOLATED 两种状态会写入毫米数。 */
typedef enum {
    AP_CM_INVALID, AP_CM_WEAK, AP_CM_SATURATED, AP_CM_FIT, AP_CM_EXTRAPOLATED
} ap3216c_estimate_t;

ap3216c_estimate_t ap3216c_estimate_mm(uint16_t ps, unsigned *mm);

/* 兼容旧版的 2、4、6 厘米三点采样接口，本演示工程不调用。 */
bool ap3216c_cal_add(ap3216c_cal_t *cal, const uint16_t samples[7]);
ap3216c_distance_t ap3216c_distance_mm(const ap3216c_cal_t *cal, uint16_t ps, unsigned *mm);

#ifdef __cplusplus
}
#endif
#endif
