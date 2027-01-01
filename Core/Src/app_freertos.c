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
#include "main.h"
#include "watch_ui.h"
#include "watch_guard.h"
#include "watch_link.h"
#include "watch_services.h"
#include "lvgl.h"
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
/* Definitions for taskMotion */
osThreadId_t taskMotionHandle;
const osThreadAttr_t taskMotion_attributes = {
  .name = "taskMotion",
  .priority = (osPriority_t) osPriorityAboveNormal,
  .stack_size = 768 * 4
};
/* Definitions for taskHealth */
osThreadId_t taskHealthHandle;
const osThreadAttr_t taskHealth_attributes = {
  .name = "taskHealth",
  .priority = (osPriority_t) osPriorityAboveNormal,
  .stack_size = 1536 * 4
};
/* Definitions for taskEnvironment */
osThreadId_t taskEnvironmentHandle;
const osThreadAttr_t taskEnvironment_attributes = {
  .name = "taskEnvironment",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 768 * 4
};
/* Definitions for taskClock */
osThreadId_t taskClockHandle;
const osThreadAttr_t taskClock_attributes = {
  .name = "taskClock",
  .priority = (osPriority_t) osPriorityNormal,
  .stack_size = 1024 * 4
};
/* Definitions for taskWatchLink */
osThreadId_t taskWatchLinkHandle;
const osThreadAttr_t taskWatchLink_attributes = {
  .name = "taskWatchLink",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 512 * 4
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

/* USER CODE BEGIN 4 */
/* 总线管理任务独占 I2C1。优先级与运动和心率任务相同。 */
osThreadId_t taskI2CHandle;
const osThreadAttr_t taskI2C_attributes = {
  .name = "taskI2C",
  .priority = osPriorityAboveNormal,
  .stack_size = 2048U
};
osThreadId_t taskHeartbeatHandle;
const osThreadAttr_t taskHeartbeat_attributes = {
  .name = "taskHeartbeat",
  .priority = (osPriority_t) osPriorityLow,
  .stack_size = 256U * 4U
};

/* 扩展板 LD1 高电平点亮。阻塞等待期间不占 CPU。
 * 只能确认低优先级任务有机会运行，不能检测单一业务任务死锁。 */
void StartTask_Heartbeat(void *argument)
{
  (void)argument;
  const uint32_t second = osKernelGetTickFreq();
  for (;;) {
    HAL_GPIO_WritePin(SYS_LED_GPIO_Port, SYS_LED_Pin, GPIO_PIN_SET);
    osDelay(second);
    guard_check();
    HAL_GPIO_WritePin(SYS_LED_GPIO_Port, SYS_LED_Pin, GPIO_PIN_RESET);
    osDelay(second);
    guard_check();
  }
}
void vApplicationStackOverflowHook(xTaskHandle task, char *name)
{
  (void)task;
  guard_failure(FAULT_STACK,name);
}

void vApplicationMallocFailedHook(void)
{
  /* 调度器启动前还没有合法的运行任务。 */
  const char *name=xTaskGetSchedulerState()==taskSCHEDULER_NOT_STARTED ?
      "startup" : pcTaskGetName(NULL);
  guard_failure(FAULT_HEAP,name);
}

/* Keil Watch 中查看各任务曾经剩余的最少栈空间和最少空闲堆，单位为字节。
 * 由低优先级任务每秒采集，保留 USART1 给镜像协议。 */
volatile struct {
  uint32_t lvgl, motion, health, environment, clock, link, heartbeat, i2c, heap;
} watch_diagnostics;

static void link_tick(uint32_t now)
{
  static uint32_t last_check;
  link_poll(now);
  if (now-last_check<1000U) return;
  last_check=now;
  watch_diagnostics.lvgl=osThreadGetStackSpace(taskLVGLHandle);
  watch_diagnostics.motion=osThreadGetStackSpace(taskMotionHandle);
  watch_diagnostics.health=osThreadGetStackSpace(taskHealthHandle);
  watch_diagnostics.environment=osThreadGetStackSpace(taskEnvironmentHandle);
  watch_diagnostics.clock=osThreadGetStackSpace(taskClockHandle);
  watch_diagnostics.link=osThreadGetStackSpace(taskWatchLinkHandle);
  watch_diagnostics.heartbeat=osThreadGetStackSpace(taskHeartbeatHandle);
  watch_diagnostics.i2c=osThreadGetStackSpace(taskI2CHandle);
  watch_diagnostics.heap=xPortGetMinimumEverFreeHeapSize();
}

/* 阻塞式初始化可能超过一个周期，错过的采样不做连续补读。 */
static void periodic(void (*tick)(uint32_t), uint32_t period, unsigned id)
{
  uint32_t next=osKernelGetTickCount();
  for (;;) {
    tick(osKernelGetTickCount());
    guard_progress(id);
    next+=period;
    uint32_t now=osKernelGetTickCount();
    if ((int32_t)(next-now)<=0) next=now+1U;
    osDelayUntil(next);
  }
}
/* USER CODE END 4 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  watch_data_init();
  board_services_init();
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

  /* creation of taskMotion */
  taskMotionHandle = osThreadNew(StartTask_Motion, NULL, &taskMotion_attributes);

  /* creation of taskHealth */
  taskHealthHandle = osThreadNew(StartTask_Health, NULL, &taskHealth_attributes);

  /* creation of taskEnvironment */
  taskEnvironmentHandle = osThreadNew(StartTask_Environment, NULL, &taskEnvironment_attributes);

  /* creation of taskClock */
  taskClockHandle = osThreadNew(StartTask_Clock, NULL, &taskClock_attributes);

  /* creation of taskWatchLink */
  taskWatchLinkHandle = osThreadNew(StartTask_WatchLink, NULL, &taskWatchLink_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  taskHeartbeatHandle = osThreadNew(StartTask_Heartbeat, NULL, &taskHeartbeat_attributes);
  taskI2CHandle = osThreadNew(StartTask_I2C, NULL, &taskI2C_attributes);
  if (!taskI2CHandle || !taskHeartbeatHandle || !taskLVGLHandle || !taskMotionHandle || !taskHealthHandle || !taskEnvironmentHandle ||
      !taskClockHandle || !taskWatchLinkHandle) Error_Handler();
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
  for (;;) {
    watch_ui_sync();
    lv_timer_handler();
    link_sample_memory();  /* 仅 LVGL 任务读取图形内存池 */
    guard_progress(GUARD_UI);
    osDelay(5);
  }
  /* USER CODE END taskLVGL */
}

/* USER CODE BEGIN Header_StartTask_Motion */
/**
* @brief Function implementing the taskMotion thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Motion */
void StartTask_Motion(void *argument)
{
  /* USER CODE BEGIN taskMotion */
  (void)argument;
  periodic(motion_tick,20,GUARD_MOTION);
  /* USER CODE END taskMotion */
}

/* USER CODE BEGIN Header_StartTask_Health */
/**
* @brief Function implementing the taskHealth thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Health */
void StartTask_Health(void *argument)
{
  /* USER CODE BEGIN taskHealth */
  (void)argument;
  periodic(health_tick,40,GUARD_HEALTH);
  /* USER CODE END taskHealth */
}

/* USER CODE BEGIN Header_StartTask_Environment */
/**
* @brief Function implementing the taskEnvironment thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Environment */
void StartTask_Environment(void *argument)
{
  /* USER CODE BEGIN taskEnvironment */
  (void)argument;
  periodic(environment_tick,10,GUARD_ENV);
  /* USER CODE END taskEnvironment */
}

/* USER CODE BEGIN Header_StartTask_Clock */
/**
* @brief Function implementing the taskClock thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_Clock */
void StartTask_Clock(void *argument)
{
  /* USER CODE BEGIN taskClock */
  (void)argument;
  periodic(clock_tick,10,GUARD_CLOCK);
  /* USER CODE END taskClock */
}

/* USER CODE BEGIN Header_StartTask_WatchLink */
/**
* @brief Function implementing the taskWatchLink thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_WatchLink */
void StartTask_WatchLink(void *argument)
{
  /* USER CODE BEGIN taskWatchLink */
  (void)argument;
  periodic(link_tick,1,GUARD_LINK);
  /* USER CODE END taskWatchLink */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

