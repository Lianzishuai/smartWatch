#include "watch_link.h"
#include "app_freertos.h"
#include "usart.h"

#include "wifi_uart.h"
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
