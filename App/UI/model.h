#pragma once
#include "lvgl.h"
#include "watch_data.h"

typedef enum { HOME, SPORT, ACTIVE, OXYGEN, ENV, CLOCK, PAGE_COUNT } Page;
enum { LOG_CAPACITY=64, LOG_ROWS=4, LOG_TOP=77, LOG_TRACK=120, LOG_ROW_HEIGHT=31 };
typedef struct {
    Page page;
    watch_data_t data;
    uint32_t now, light_at;
    uint8_t light;
    bool vibrate, automatic, blink, log_open;
    bool sync_ack;
    uint32_t sync_tap;
    uint8_t log_head, log_count, log_offset;
    char log[LOG_CAPACITY][40];
} Watch;
static inline int log_limit(const Watch *w)
{
    return w->log_count>LOG_ROWS ? w->log_count-LOG_ROWS : 0;
}
static inline int log_thumb(const Watch *w)
{
    int height=log_limit(w) ? LOG_TRACK*LOG_ROWS/w->log_count : LOG_TRACK;
    return height<18 ? 18 : height;
}
static inline int log_thumb_y(const Watch *w)
{
    int limit=log_limit(w);
    return LOG_TOP+(limit ? (LOG_TRACK-log_thumb(w))*w->log_offset/limit : 0);
}
void draw_watch(lv_draw_ctx_t *ctx, const Watch *w);
#ifdef UI_HOST_TEST
const Watch *test_watch(void);
#endif
