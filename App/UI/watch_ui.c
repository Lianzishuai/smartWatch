#include "watch_ui.h"
#include "watch_link.h"
#include "watch_display.h"
#include "lvgl.h"
#include "pages.h"
#include "app_freertos.h"

#if LV_COLOR_DEPTH != 16 || !LV_COLOR_16_SWAP
#error SPI1 requires RGB565 with the most significant byte first
#endif
_Static_assert(configTICK_RATE_HZ == 1000, "LVGL requires a 1 ms RTOS tick");

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels)
{
    watch_display_write(area->x1, area->y1, area->x2, area->y2, (const uint8_t *)pixels);
    link_capture(area->x1, area->y1, area->x2, area->y2, (const uint8_t *)pixels);
    if (lv_disp_flush_is_last(drv)) {
        link_first_frame();
    }
    lv_disp_flush_ready(drv);
}

static void read_pointer(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;
    static lv_point_t last;
    uint16_t x, y;
    bool pressed;
    if (link_pointer(&x, &y, &pressed, xTaskGetTickCount())) {
        last.x = x; last.y = y;
        data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    } else if (watch_touch_read(&x, &y)) {
        last.x = x;
        last.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point = last;
}

void watch_ui_init(void)
{
    static lv_color_t pixels[WATCH_WIDTH * 20];
    static lv_disp_draw_buf_t buffer;
    static lv_disp_drv_t display;
    static lv_indev_drv_t touch;

    watch_display_init();
    lv_init();
    lv_disp_draw_buf_init(&buffer, pixels, NULL, sizeof(pixels) / sizeof(pixels[0]));
    lv_disp_drv_init(&display);
    display.hor_res = WATCH_WIDTH;
    display.ver_res = WATCH_HEIGHT;
    display.draw_buf = &buffer;
    display.flush_cb = flush;
    if (lv_disp_drv_register(&display) == NULL) Error_Handler();

    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = read_pointer;
    if (lv_indev_drv_register(&touch) == NULL) Error_Handler();

    pages_init();
}
