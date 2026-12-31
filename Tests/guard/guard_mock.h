#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t registers[9]={123,456,789};
static unsigned feeds, reset_flag, motor_off;
#define RTC_BKP_DR3 3
#define HAL_RTCEx_BKUPRead(h,i) registers[i]
#define HAL_RTCEx_BKUPWrite(h,i,v) (registers[i]=(v))
#define HAL_PWR_EnableBkUpAccess() ((void)0)
#define __HAL_RCC_GET_FLAG(f) reset_flag
#define __HAL_RCC_CLEAR_RESET_FLAGS() (reset_flag=0)
#define __HAL_DBGMCU_FREEZE_IWDG() ((void)0)
#define LL_IWDG_Enable(x) ((void)0)
#define LL_IWDG_EnableWriteAccess(x) ((void)0)
#define LL_IWDG_PRESCALER_64 4
#define LL_IWDG_SetPrescaler(x,v) assert((v)==4)
#define LL_IWDG_SetReloadCounter(x,v) assert((v)==3999)
#define LL_IWDG_IsReady(x) 1
#define LL_IWDG_ReloadCounter(x) (++feeds)
#define __disable_irq() ((void)0)
#define __DSB() ((void)0)
#define GPIO_PIN_RESET 0
#define HAL_GPIO_WritePin(a,b,c) do {assert((c)==0); motor_off++;} while(0)
