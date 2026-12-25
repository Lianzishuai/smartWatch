/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : app_freertos.c
  * Description        : FreeRTOS applicative file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "app_freertos.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "watch_ui.h"
#include "lvgl.h"
#include "usart.h"
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for taskLVGL */
osThreadId_t taskLVGLHandle;
const osThreadAttr_t taskLVGL_attributes = {
  .name = "taskLVGL",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 4096 * 4
};
/* Definitions for taskLed */
osThreadId_t taskLedHandle;
const osThreadAttr_t taskLed_attributes = {
  .name = "taskLed",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 256 * 4
};
/* Definitions for taskLog */
osThreadId_t taskLogHandle;
const osThreadAttr_t taskLog_attributes = {
  .name = "taskLog",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 512 * 4
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

/* USER CODE BEGIN 4 */
void vApplicationStackOverflowHook(xTaskHandle xTask, char *pcTaskName)
{
   (void)xTask;
   (void)pcTaskName;
   Error_Handler();
}
/* USER CODE END 4 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */
  /* creation of taskLVGL */
  taskLVGLHandle = osThreadNew(StartTask_LVGL, NULL, &taskLVGL_attributes);

  /* creation of taskLed */
  taskLedHandle = osThreadNew(StartTask_Led, NULL, &taskLed_attributes);

  /* creation of taskLog */
  taskLogHandle = osThreadNew(StartTask_Log, NULL, &taskLog_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  if (!taskLVGLHandle || !taskLedHandle || !taskLogHandle) {
    Error_Handler();
  }
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}
/* USER CODE BEGIN Header_StartTask_LVGL */
/**
* @brief Function implementing the taskLVGL thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_LVGL */
void StartTask_LVGL(void *argument)
{
  /* USER CODE BEGIN taskLVGL */
  (void)argument;
  watch_ui_init();
  for(;;)
  {
    lv_timer_handler();
    osDelay(5);
  }
  /* USER CODE END taskLVGL */
}

/* USER CODE BEGIN Header_StartTask_Led */
/**
* @brief Function implementing the taskLed thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Led */
void StartTask_Led(void *argument)
{
  /* USER CODE BEGIN taskLed */
  (void)argument;
  uint32_t next = osKernelGetTickCount();
  for(;;)
  {
    HAL_GPIO_TogglePin(led3_GPIO_Port, led3_Pin);
    next += 500U;
    osDelayUntil(next);
  }
  /* USER CODE END taskLed */
}

/* USER CODE BEGIN Header_StartTask_Log */
/**
* @brief Function implementing the taskLog thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Log */
void StartTask_Log(void *argument)
{
  /* USER CODE BEGIN taskLog */
  (void)argument;
  uint32_t next = osKernelGetTickCount();
  unsigned long count = 0;
  char line[64];
  for(;;)
  {
    int n = snprintf(line, sizeof(line), "smartWatch taskLog #%lu\r\n", ++count);
    if (n > 0 && (size_t)n < sizeof(line)) {
      HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)n, 50);
    }
    next += 1000U;
    osDelayUntil(next);
  }
  /* USER CODE END taskLog */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

