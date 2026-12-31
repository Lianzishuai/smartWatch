#include "watch_ui.h"
#include "watch_link.h"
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

static lv_obj_t *brightness, *value;

void watch_ui_sync(void)
{
    if (!brightness) return;
    uint8_t level = link_brightness();
    static int previous = -1;
    if (level != previous && !lv_slider_is_dragged(brightness)) {
        lv_slider_set_value(brightness, level, LV_ANIM_OFF);
        lv_label_set_text_fmt(value, "%d%%", level);
        previous = level;
    }
}

#if !WATCH_WIDGETS_DEMO
static void adjust(lv_event_t *event)
{
    (void)event;
    int p = lv_slider_get_value(brightness);
    link_dim(p);
    lv_label_set_text_fmt(value, "%d%%", p);
}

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
    lv_label_set_text(title, "WATCHLINK   /   STM32U575");
    lv_obj_set_style_text_color(title, lv_color_hex(0x63E6C1), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_32, 0);
    lv_label_set_text(label, "Hello Makeru!");
    lv_obj_align(label, LV_ALIGN_CENTER, 0, -48);

    lv_obj_t *button = lv_btn_create(screen);
    lv_obj_set_size(button, 166, 52);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 6);
    lv_obj_set_style_radius(button, 26, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x63E6C1), 0);
    lv_obj_set_style_text_color(button, lv_color_hex(0x0B1725), 0);
    lv_obj_add_event_cb(button, count_tap, LV_EVENT_CLICKED, label);
    lv_obj_t *caption = lv_label_create(button);
    lv_obj_set_style_text_font(caption, &lv_font_montserrat_20, 0);
    lv_label_set_text(caption, "Click Me");
    lv_obj_center(caption);

    brightness = lv_slider_create(screen);
    lv_obj_set_size(brightness, 194, 8);
    lv_obj_align(brightness, LV_ALIGN_TOP_LEFT, 32, 183);
    lv_obj_set_style_bg_color(brightness, lv_color_hex(0x63E6C1), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(brightness, lv_color_hex(0x63E6C1), LV_PART_KNOB);
    lv_obj_add_event_cb(brightness, adjust, LV_EVENT_VALUE_CHANGED, NULL);
    value = lv_label_create(screen);
    lv_obj_align(value, LV_ALIGN_TOP_RIGHT, -30, 179);
    watch_ui_sync();

    lv_obj_t *footer = lv_label_create(screen);
    lv_label_set_text(footer, "FreeRTOS   +   LVGL 8.3.11");
    lv_obj_set_style_text_color(footer, lv_color_hex(0xAAC2D5), 0);

    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -9);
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
