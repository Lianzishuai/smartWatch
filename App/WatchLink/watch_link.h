#pragma once
#include <stdbool.h>
#include <stdint.h>

void link_capture(int x1, int y1, int x2, int y2, const uint8_t *pixels);
void link_first_frame(void);
void link_poll(uint32_t now);
bool link_pointer(uint16_t *x, uint16_t *y, bool *pressed, uint32_t now);
uint8_t link_brightness(void);
bool link_take_dim(void);
void link_dim(uint8_t percent);

/* 接口分层便于在电脑上复用整个镜像协议和 LVGL 输入路径。 */
void board_link_init(void);
void board_pwm(uint8_t percent);
int board_get_byte(void);
bool board_can_send(void);
bool board_send(uint8_t *data, uint16_t n);
void board_lock(void);
void board_unlock(void);
