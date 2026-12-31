#pragma once
#include <stdint.h>
#include <stddef.h>
#define configTICK_RATE_HZ 1000
#define HAL_OK 0
#define GPIO_PIN_SET 1
#define GPIO_PIN_RESET 0
#define LCD_DC_GPIO_Port 0
#define LCD_RST_GPIO_Port 0
#define LCD_BL_GPIO_Port 0
#define TP_RST_GPIO_Port 0
#define LCD_DC_Pin 1
#define LCD_RST_Pin 2
#define LCD_BL_Pin 3
#define TP_RST_Pin 4
#define I2C_MEMADD_SIZE_8BIT 1
typedef int GPIO_PinState;
extern int hspi1,hi2c1;
uint32_t xTaskGetTickCount(void);
void Error_Handler(void);
void osDelay(uint32_t);
void HAL_GPIO_WritePin(int,int,int);
int HAL_SPI_Transmit(int*,const uint8_t*,uint16_t,int);
int HAL_I2C_Mem_Read(int*,int,int,int,uint8_t*,int,int);
