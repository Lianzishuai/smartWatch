#ifndef WATCH_DISPLAY_H
#define WATCH_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

enum { WATCH_WIDTH = 320, WATCH_HEIGHT = 240 };

void watch_display_init(void);
void watch_display_write(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                         const uint8_t *rgb565_be);
bool watch_touch_read(uint16_t *x, uint16_t *y);

#endif
