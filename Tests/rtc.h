/* 主机测试专用。Keil 工程不将这个目录加入包含路径。 */
#ifndef RTC_MOCK_H
#define RTC_MOCK_H
#include "main.h"
enum {RTC_BKP_DR1=1, RTC_BKP_DR2=2};
#include <stdint.h>
#ifndef FAKE_HAL
typedef int HAL_StatusTypeDef;
enum { HAL_OK = 0 };
#endif
typedef int RTC_HandleTypeDef;
extern RTC_HandleTypeDef hrtc;
typedef struct { uint8_t Hours,Minutes,Seconds,DayLightSaving,StoreOperation; } RTC_TimeTypeDef;
typedef struct { uint8_t Year,Month,Date,WeekDay; } RTC_DateTypeDef;
enum { RTC_BKP_DR0,RTC_FORMAT_BIN,RTC_DAYLIGHTSAVING_NONE,RTC_STOREOPERATION_RESET };
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *,RTC_TimeTypeDef *,int);
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *,RTC_DateTypeDef *,int);
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *,RTC_TimeTypeDef *,int);
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *,RTC_DateTypeDef *,int);
uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *,int);
void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *,int,uint32_t);
#endif
