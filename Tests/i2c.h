#pragma once
#include "main.h"
#define HAL_I2C_ERROR_AF 4
int HAL_I2C_GetError(int*);
int HAL_I2C_Mem_Write(int*,int,int,int,uint8_t*,int,int);
int HAL_I2C_Master_Transmit(int*,int,uint8_t*,int,int);
int HAL_I2C_Master_Receive(int*,int,uint8_t*,int,int);
