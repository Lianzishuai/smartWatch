/* 用模拟备份寄存器和影子锁验证实际 clock_store.c，不依赖开发板。 */
#include "rtc.h"
#include "clock_store.h"
#include <assert.h>
#include <stdio.h>

RTC_HandleTypeDef hrtc;
static RTC_TimeTypeDef tm_reg;
static RTC_DateTypeDef date_reg;
static uint32_t backup[3];
static bool fail_date, locked;

HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, int format)
{
    assert(h==&hrtc && format==RTC_FORMAT_BIN && !locked);
    locked=true;
    *t=tm_reg;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, int format)
{
    assert(h==&hrtc && format==RTC_FORMAT_BIN && locked);
    locked=false;
    *d=date_reg;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, int format)
{
    assert(h==&hrtc && format==RTC_FORMAT_BIN && !backup[0]);
    tm_reg=*t;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, int format)
{
    assert(h==&hrtc && format==RTC_FORMAT_BIN && !backup[0]);
    if (fail_date) return 1;
    date_reg=*d;
    return HAL_OK;
}
uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *h,int n)
{
    assert(h==&hrtc && n>=0 && n<3);
    return backup[n];
}
void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *h,int n,uint32_t v)
{
    assert(h==&hrtc && n>=0 && n<3);
    backup[n]=v;
}


/* 检查闰日、星期、日期写入失败时的有效标记清除。 */
void mock_rtc_check(void)
{
    clock_time_t t={2024,2,29,23,59,59};
    assert(!clock_store_valid() && clock_weekday(&t)==4);
    assert(clock_store_save(&t) && clock_store_valid());
    t.year=2025;
    assert(!clock_store_save(&t) && clock_store_valid());
    t.month=3;
    fail_date=true;
    assert(!clock_store_save(&t) && !clock_store_valid());
    fail_date=false;
    tm_reg=(RTC_TimeTypeDef){0};
    date_reg=(RTC_DateTypeDef){0};
}
void mock_rtc_invalidate(void) { backup[0]=0; }
void mock_rtc_day(void) { date_reg.Date=27; date_reg.WeekDay=7; }
void mock_rtc_second(void) {
    if (++tm_reg.Seconds==60) {tm_reg.Seconds=0; ++tm_reg.Minutes;}
}
