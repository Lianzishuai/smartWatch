#pragma once
#include "lvgl.h"
#include "watch_data.h"

typedef enum { HOME, SPORT, ACTIVE, OXYGEN, ENV, CLOCK, PAGE_COUNT } Page;
typedef struct {
    Page page;
    watch_data_t data;
    uint32_t now, light_at;
    uint8_t light;
    bool vibrate, automatic, blink, log_open;
    char log[4][64];
} Watch;
void draw_watch(lv_draw_ctx_t *ctx, const Watch *w);
#ifdef UI_HOST_TEST
const Watch *test_watch(void);
#endif
