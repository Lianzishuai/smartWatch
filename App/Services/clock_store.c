/* 参考 STM32CubeU5 STM32U575I-EV / RTC_Calendar 的备份标记和日历读取顺序。 */
#include "clock_store.h"
#include "rtc.h"

#define CLOCK_SIGNATURE 0x57525431U

static bool read_calendar(clock_time_t *out)
{
    RTC_TimeTypeDef tm = {0};
    RTC_DateTypeDef date = {0};
    /* 先读时间，再读日期释放影子寄存器锁，避免午夜读到不配套的两天数据。 */
    HAL_StatusTypeDef a = HAL_RTC_GetTime(&hrtc, &tm, RTC_FORMAT_BIN);
    HAL_StatusTypeDef b = HAL_RTC_GetDate(&hrtc, &date, RTC_FORMAT_BIN);
    if (a != HAL_OK || b != HAL_OK) return false;
    clock_time_t t = {2000U+date.Year, date.Month, date.Date, tm.Hours, tm.Minutes, tm.Seconds};
    if (!clock_valid(&t) || date.WeekDay != clock_weekday(&t)) return false;
    *out=t;
    return true;
}

bool clock_store_read(clock_time_t *time)
{
    return time && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR0) == CLOCK_SIGNATURE && read_calendar(time);
}

bool clock_store_valid(void)
{
    clock_time_t time;
    return clock_store_read(&time);
}

bool clock_store_save(const clock_time_t *t)
{
    if (!clock_valid(t)) return false;
    RTC_TimeTypeDef tm = {0};
    RTC_DateTypeDef date = {0};
    tm.Hours=(uint8_t)t->hour;
    tm.Minutes=(uint8_t)t->minute;
    tm.Seconds=(uint8_t)t->second;
    tm.DayLightSaving=RTC_DAYLIGHTSAVING_NONE;
    tm.StoreOperation=RTC_STOREOPERATION_RESET;
    date.Year=(uint8_t)(t->year-2000U);
    date.Month=(uint8_t)t->month;
    date.Date=(uint8_t)t->day;
    date.WeekDay=(uint8_t)clock_weekday(t);
    /* 写入中途掉电不能留下伪有效标记。仅在两次写入和回读均成功后提交。 */
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR0,0U);
    if (HAL_RTC_SetTime(&hrtc,&tm,RTC_FORMAT_BIN)!=HAL_OK ||
        HAL_RTC_SetDate(&hrtc,&date,RTC_FORMAT_BIN)!=HAL_OK) return false;
    clock_time_t check;
    if (!read_calendar(&check) || check.year!=t->year || check.month!=t->month ||
        check.day!=t->day || check.hour!=t->hour || check.minute!=t->minute ||
        check.second!=t->second) return false;
    HAL_RTCEx_BKUPWrite(&hrtc,RTC_BKP_DR0,CLOCK_SIGNATURE);
    return HAL_RTCEx_BKUPRead(&hrtc,RTC_BKP_DR0)==CLOCK_SIGNATURE;
}
