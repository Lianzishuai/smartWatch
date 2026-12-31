#ifndef CLOCK_STORE_H
#define CLOCK_STORE_H
#include "wifi_rtc.h"

/* 复位后先检查备份域，再决定是否让 CubeMX 写初始日历。 */
bool clock_store_valid(void);
bool clock_store_read(clock_time_t *time);
bool clock_store_save(const clock_time_t *time);
#endif
