#pragma once
#include "watch_data.h"
#include "sensor_bus.h"
#include "sht20.h"
#include "wifi_rtc.h"

void motion_tick(uint32_t now);
void health_tick(uint32_t now);
void environment_tick(uint32_t now);
void clock_tick(uint32_t now);

/* 硬件接口在 BSP 实现，电脑测试替换这组接口即可运行相同的业务逻辑。 */
void board_services_init(void);
sensor_bus_t board_sensor_bus(void);
sht20_bus_t board_climate_bus(void);
bool board_touch_report(uint8_t data[5]);
bool board_vibrate(void);
bool board_read_steps(uint32_t date, uint32_t *steps);
void board_save_steps(uint32_t date, uint32_t steps);
net_io_t board_network(void);
int board_wifi_read(void);
bool clock_store_read(clock_time_t *time);
