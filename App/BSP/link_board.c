#include "watch_link.h"
#include "app_freertos.h"
#include "usart.h"

#include "wifi_uart.h"
#include "timers.h"
#define WLMON_HEAP4
static volatile bool task_clock;
#define WLMON_US() (task_clock ? TIM5->CNT : 0u)
/* Cortex-M33 任务栈向低地址增长。调度暂停时，仅本任务的实时 PSP
 * 有效，其他任务使用 PendSV 保存到 TCB 首字段的栈指针。 */
#include <string.h>
#if portSTACK_GROWTH != -1 || configMAX_TASK_NAME_LEN > 16
#error "Check stack growth and task record layout for this port"
#endif
static uintptr_t watch_stack_pointer(TaskHandle_t task)
{
    if (task == xTaskGetCurrentTaskHandle()) return (uintptr_t)__get_PSP();
    const volatile StackType_t *saved;
    /* 本工程 FreeRTOS tasks.c 要求 pxTopOfStack 为 TCB 第一项。 */
    memcpy(&saved, task, sizeof saved);
    return (uintptr_t)saved;
}
#define WLMON_STACK_POINTER(t) watch_stack_pointer(t)
#define WLMON_IMPLEMENTATION
#include "watch_monitor.h"

/* Generated CMSIS attributes express stack size in bytes, FreeRTOS in words. */
extern const osThreadAttr_t taskLVGL_attributes, taskWatchLink_attributes,
    taskHealth_attributes, taskMotion_attributes, taskEnvironment_attributes, taskClock_attributes, taskHeartbeat_attributes, taskI2C_attributes;

/* 所有任务在调度器启动前创建。第一次收到 1.3 请求时，系统任务也已可查询。
 * CMSIS 的 stack_size 已经是字节，FreeRTOS 的两个系统栈按字数换算。 */
static void register_stacks(void)
{
    wlmon_stack(taskLVGLHandle,taskLVGL_attributes.stack_size,1);
    wlmon_stack(taskWatchLinkHandle,taskWatchLink_attributes.stack_size,1);
    wlmon_stack(taskMotionHandle,taskMotion_attributes.stack_size,1);
    wlmon_stack(taskHealthHandle,taskHealth_attributes.stack_size,1);
    wlmon_stack(taskEnvironmentHandle,taskEnvironment_attributes.stack_size,1);
    wlmon_stack(taskClockHandle,taskClock_attributes.stack_size,1);
    wlmon_stack(taskI2CHandle,taskI2C_attributes.stack_size,1);
    wlmon_stack(taskHeartbeatHandle,taskHeartbeat_attributes.stack_size,1);
    WLMON_RECORD(xTaskGetIdleTaskHandle(),configMINIMAL_STACK_SIZE,2);
    WLMON_RECORD(xTimerGetTimerDaemonTaskHandle(),configTIMER_TASK_STACK_DEPTH,2);
}


void board_memory(LinkMemory *s)
{
    s->heap_size = configTOTAL_HEAP_SIZE;
    s->heap_free = xPortGetFreeHeapSize();
    s->heap_low = xPortGetMinimumEverFreeHeapSize();
    s->valid |= 1u;
    const TaskHandle_t handles[] = {
        (TaskHandle_t)taskLVGLHandle, (TaskHandle_t)taskWatchLinkHandle,
        xTaskGetIdleTaskHandle(), xTimerGetTimerDaemonTaskHandle()
    };
    const uint32_t sizes[] = {
        taskLVGL_attributes.stack_size, taskWatchLink_attributes.stack_size,
        configMINIMAL_STACK_SIZE * sizeof(StackType_t),
        configTIMER_TASK_STACK_DEPTH * sizeof(StackType_t)
    };
    for (unsigned i = 0; i < 4; ++i) {
        if (!handles[i]) continue; /* NULL would measure the calling task. */
        uint32_t low = uxTaskGetStackHighWaterMark(handles[i]) * sizeof(StackType_t);
        if (!sizes[i] || low > sizes[i]) continue;
        s->stack[i].size = sizes[i];
        s->stack[i].low = low;
        s->valid |= (uint8_t)(4u << i);
    }
}

/* Only the scheduler hook and the sampling critical section touch meter.
 * TIM5 is a dedicated free-running counter. No IRQ, pins, or task required.
 * APB1 prescaler is 1 in smartWatch. TIM2 PWM and TIM7 HAL tick are unchanged. */
static CpuMeter meter;
static volatile bool measuring;

void watch_cpu_switch(const void *task)
{
    if (measuring) cpu_enter(&meter, task, TIM5->CNT);
    else wlmon_switch(task);
}

void board_cpu_stop(void)
{
    if (!measuring) return;
    taskENTER_CRITICAL();
    measuring = false;
    TIM5->CR1 = 0;
    __HAL_RCC_TIM5_CLK_DISABLE();
    taskEXIT_CRITICAL();
}

static void clock_start(uint32_t hz)
{
    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->CR1 = 0;
    TIM5->DIER = 0;
    TIM5->PSC = hz / 1000000u - 1u;
    TIM5->ARR = UINT32_MAX;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->SR = 0;
    TIM5->CR1 = TIM_CR1_CEN;
}

void board_tasks_stop(void)
{
    wlmon_stop();
    if (task_clock) {
        TIM5->CR1 = 0;
        __HAL_RCC_TIM5_CLK_DISABLE();
        task_clock=false;
    }
}

uint16_t board_task_frame(uint8_t *dst, uint16_t capacity, const uint32_t *pool)
{
    if (!task_clock) {
        register_stacks();
        uint32_t hz=HAL_RCC_GetPCLK1Freq();
        if (hz>=1000000u && !(hz%1000000u) && hz==SystemCoreClock) {
            clock_start(hz);
            task_clock=true;
        }
    }
    return wlmon_frame(dst,capacity,pool);
}

void board_cpu_sample(CpuWindow *out, uint32_t tick)
{
    if (!measuring) {
        *out = (CpuWindow){0}; /* baseline only */
        uint32_t hz = HAL_RCC_GetPCLK1Freq();
        if (hz < 1000000u || hz % 1000000u || hz != SystemCoreClock ||
            configTICK_RATE_HZ != 1000u) {
            out->state = CPU_INVALID;
            return;
        }
        meter.id[CPU_LVGL] = taskLVGLHandle;
        meter.id[CPU_LINK] = taskWatchLinkHandle;
        meter.id[CPU_IDLE] = xTaskGetIdleTaskHandle();
        meter.id[CPU_TIMER] = xTimerGetTimerDaemonTaskHandle();
        for (unsigned i=0; i<CPU_COUNT; ++i) {
            if (!meter.id[i]) { out->state = CPU_INVALID; return; }
        }
        clock_start(hz);
        taskENTER_CRITICAL();
        cpu_begin(&meter, xTaskGetCurrentTaskHandle(), TIM5->CNT, tick);
        measuring = true;
        taskEXIT_CRITICAL();
    } else {
        taskENTER_CRITICAL();
        cpu_finish(&meter, TIM5->CNT, tick, out);
        taskEXIT_CRITICAL();
    }
}

static DMA_HandleTypeDef dma;
static uint8_t byte_in, ring[256];
static volatile uint8_t wr, rd;

void board_lock(void)   { taskENTER_CRITICAL(); }
void board_unlock(void) { taskEXIT_CRITICAL(); }

/* CubeMX 先把 PB10 拉低。首帧完成后再启用背光，160 MHz / 80 / 1000 = 2 kHz。 */
void board_pwm(uint8_t percent)
{
    TIM2->CCR3 = (uint32_t)percent * 10U;
}

void board_link_init(void)
{
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = 79;
    TIM2->ARR = 999;
    TIM2->CCR3 = 0;
    TIM2->CCMR2 = TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3PE;
    TIM2->CCER = TIM_CCER_CC3E;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;
    GPIO_InitTypeDef g = {0};
    g.Pin = LCD_BL_Pin;
    g.Mode = GPIO_MODE_AF_PP;
    g.Alternate = GPIO_AF1_TIM2;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LCD_BL_GPIO_Port, &g);

    /* USART1 TX 交给 GPDMA，直到 DMA 和 UART 传输完成才允许重用发送缓冲。 */
    __HAL_RCC_GPDMA1_CLK_ENABLE();
    dma.Instance = GPDMA1_Channel0;
    dma.Init.Request = GPDMA1_REQUEST_USART1_TX;
    dma.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
    dma.Init.Direction = DMA_MEMORY_TO_PERIPH;
    dma.Init.SrcInc = DMA_SINC_INCREMENTED;
    dma.Init.DestInc = DMA_DINC_FIXED;
    dma.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_BYTE;
    dma.Init.DestDataWidth = DMA_DEST_DATAWIDTH_BYTE;
    dma.Init.Priority = DMA_LOW_PRIORITY_LOW_WEIGHT;
    dma.Init.SrcBurstLength = 1;
    dma.Init.DestBurstLength = 1;
    dma.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT0;
    dma.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    dma.Init.Mode = DMA_NORMAL;
    if (HAL_DMA_Init(&dma) != HAL_OK) Error_Handler();
    __HAL_LINKDMA(&huart1, hdmatx, dma);
    HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel0_IRQn);
    HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    if (HAL_UART_Receive_IT(&huart1, &byte_in, 1) != HAL_OK) Error_Handler();
}

void GPDMA1_Channel0_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void USART1_IRQHandler(void) { HAL_UART_IRQHandler(&huart1); }

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart == &huart5) { wifi_rx_done(); return; }
    if (uart != &huart1) return;
    uint8_t next = (uint8_t)(wr + 1);
    if (next != rd) {
        ring[wr] = byte_in;
        __DMB();
        wr = next;
    }
    HAL_UART_Receive_IT(uart, &byte_in, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart == &huart5) { wifi_rx_error(); return; }
    if (uart == &huart1 && uart->RxState == HAL_UART_STATE_READY)
        HAL_UART_Receive_IT(uart, &byte_in, 1);
}

int board_get_byte(void)
{
    if (rd == wr) return -1;
    uint8_t value = ring[rd];
    rd++;
    return value;
}

bool board_can_send(void) { return huart1.gState == HAL_UART_STATE_READY; }
bool board_send(uint8_t *data, uint16_t n)
{
    return HAL_UART_Transmit_DMA(&huart1, data, n) == HAL_OK;
}
