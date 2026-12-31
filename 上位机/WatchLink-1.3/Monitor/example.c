/* STM32U575 HAL, single-core FreeRTOS. Optional standalone example.
 * Do not add this file to UI_Test: its UART is already shared with the LCD.
 * Call wlmon_poll() from one existing task at least every 100 ms.
 * Enable the UART global interrupt and call HAL_UART_IRQHandler in its IRQ. */
#include "FreeRTOS.h"
#include "task.h"
#include "usart.h"
#define WLMON_UART huart1
#define WLMON_HEAP4
#define WLMON_U5_TIM5
#define WLMON_IMPLEMENTATION
#include "watch_monitor.h"
