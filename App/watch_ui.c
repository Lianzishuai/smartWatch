#include "watch_ui.h"
#include "watch_display.h"
#include "lvgl.h"
#include "demos/lv_demos.h"
#include "app_freertos.h"

#ifndef WATCH_WIDGETS_DEMO
#define WATCH_WIDGETS_DEMO 0
#endif

#if LV_COLOR_DEPTH != 16 || !LV_COLOR_16_SWAP
#error SPI1 requires RGB565 with the most significant byte first
#endif
_Static_assert(configTICK_RATE_HZ == 1000, "LVGL requires a 1 ms RTOS tick");

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels)
{
    watch_display_write(area->x1, area->y1, area->x2, area->y2, (const uint8_t *)pixels);
    if (lv_disp_flush_is_last(drv)) {
        HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_SET);
    }
    lv_disp_flush_ready(drv);
}

static void read_pointer(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;
    static lv_point_t last;
    uint16_t x, y;
    if (watch_touch_read(&x, &y)) {
        last.x = x;
        last.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point = last;
}

#if !WATCH_WIDGETS_DEMO
static void count_tap(lv_event_t *event)
{
    static uint32_t count;
    lv_obj_t *label = lv_event_get_user_data(event);
    lv_label_set_text_fmt(label, "Taps: %lu", (unsigned long)++count);
}

static void show_test(void)
{
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0B1725), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xF3FAFF), 0);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "SMARTWATCH   /   STM32U5");
    lv_obj_set_style_text_color(title, lv_color_hex(0x63E6C1), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_32, 0);
    lv_label_set_text(label, "Hello Makeru!");
    lv_obj_align(label, LV_ALIGN_CENTER, 0, -39);

    lv_obj_t *button = lv_btn_create(screen);
    lv_obj_set_size(button, 166, 52);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 25);
    lv_obj_set_style_radius(button, 26, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x63E6C1), 0);
    lv_obj_set_style_text_color(button, lv_color_hex(0x0B1725), 0);
    lv_obj_add_event_cb(button, count_tap, LV_EVENT_CLICKED, label);
    lv_obj_t *caption = lv_label_create(button);
    lv_obj_set_style_text_font(caption, &lv_font_montserrat_20, 0);
    lv_label_set_text(caption, "Click Me");
    lv_obj_center(caption);

    lv_obj_t *footer = lv_label_create(screen);
    lv_label_set_text(footer, "FreeRTOS   +   LVGL 8.3.11");
    lv_obj_set_style_text_color(footer, lv_color_hex(0xAAC2D5), 0);
    /* Reserve the lower right corner for the LVGL performance overlay. */
    lv_obj_align(footer, LV_ALIGN_BOTTOM_LEFT, 18, -13);
}
#endif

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

#if WATCH_WIDGETS_DEMO
    lv_demo_widgets();
#else
    show_test();
#endif
}
