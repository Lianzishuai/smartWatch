#pragma once
#include "watch_services.h"
#include "cmsis_os2.h"
extern unsigned motors;
extern bool no_finger,no_imu,no_ox,no_light,bad_crc,fifo_overflow,walking,disturb;
extern unsigned als,udp_test;
extern int ticks, motor;
int mock_mem_read(int addr,int reg,uint8_t *data,int n);
void mock_tick(int now);
void mock_disconnect(void);
void mock_rtc_day(void);
void mock_rtc_check(void);
void mock_rtc_invalidate(void);
