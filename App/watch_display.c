#include "watch_display.h"
#include "spi.h"
#include "i2c.h"
#include "cmsis_os2.h"

/* ILI9341 9.3: landscape with the ribbon at the top. MV exchanges axes,
 * MY reverses the panel rows. MX must stay clear or text is mirrored.
 * Panel (column, row) = (screen_y, 319 - screen_x). */
enum {
    LCD_MADCTL_MY = 0x80,
    LCD_MADCTL_MV = 0x20,
    LCD_MADCTL_BGR = 0x08,
    LCD_LANDSCAPE = LCD_MADCTL_MY | LCD_MADCTL_MV | LCD_MADCTL_BGR
};

/* FS_2.8_SPI V5.5 ties CSX low. PA4 is D/CX, not hardware NSS. */
static void send_spi(GPIO_PinState dc, const uint8_t *bytes, uint16_t count)
{
    HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, dc);
    if (HAL_SPI_Transmit(&hspi1, bytes, count, 100) != HAL_OK) {
        Error_Handler();
    }
}

static void command(uint8_t cmd, const uint8_t *data, uint16_t count)
{
    send_spi(GPIO_PIN_RESET, &cmd, 1);
    if (count) send_spi(GPIO_PIN_SET, data, count);
}

void watch_display_init(void)
{
    /* Panel supplier's ILI9341-Init-28 sequence, rotated to landscape. */
    static const struct {
        uint8_t cmd, count, data[15];
    } init[] = {
        {0xCF, 3, {0x00,0xC9,0x30}},
        {0xED, 4, {0x64,0x03,0x12,0x81}},
        {0xE8, 3, {0x85,0x01,0x78}},
        {0xCB, 5, {0x39,0x2C,0x00,0x34,0x02}},
        {0xF7, 1, {0x20}},
        {0xEA, 2, {0x00,0x00}},
        {0xC0, 1, {0x21}},
        {0xC1, 1, {0x10}},
        {0xC5, 2, {0x2B,0x2C}},
        {0xC7, 1, {0xC2}},
        {0xF6, 3, {0x01,0x30,0x00}},
        {0xB6, 2, {0x0A,0xA2}},
        {0x36, 1, {LCD_LANDSCAPE}},
        {0x3A, 1, {0x55}}, /* RGB565 */
        {0xB1, 2, {0x00,0x18}},
        {0xF2, 1, {0x00}},
        {0x26, 1, {0x01}},
        {0xE0,15, {0x0F,0x2D,0x2A,0x0E,0x11,0x09,0x59,0xB9,
                   0x46,0x0C,0x10,0x03,0x18,0x2A,0x00}},
        {0xE1,15, {0x00,0x12,0x15,0x01,0x0E,0x06,0x26,0x46,
                   0x39,0x03,0x0F,0x0C,0x27,0x15,0x0F}}
    };

    HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(TP_RST_GPIO_Port, TP_RST_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
    osDelay(20);
    HAL_GPIO_WritePin(TP_RST_GPIO_Port, TP_RST_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
    /* The LCD start-up delays also cover FT6336G's 300 ms reset recovery. */
    osDelay(130);
    for (size_t i = 0; i < sizeof(init) / sizeof(init[0]); ++i) {
        command(init[i].cmd, init[i].data, init[i].count);
    }
    command(0x21, NULL, 0);
    command(0x11, NULL, 0);
    osDelay(130);
    command(0x29, NULL, 0);
    osDelay(120);
}

void watch_display_write(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                         const uint8_t *rgb565_be)
{
    const uint8_t cols[] = {x1 >> 8, x1 & 255, x2 >> 8, x2 & 255};
    const uint8_t rows[] = {y1 >> 8, y1 & 255, y2 >> 8, y2 & 255};
    command(0x2A, cols, sizeof(cols));
    command(0x2B, rows, sizeof(rows));
    command(0x2C, NULL, 0);
    uint32_t remaining = 2U * (x2 - x1 + 1U) * (y2 - y1 + 1U);
    while (remaining) {
        uint16_t n = remaining > 32768U ? 32768U : (uint16_t)remaining;
        send_spi(GPIO_PIN_SET, rgb565_be, n);
        rgb565_be += n;
        remaining -= n;
    }
}

bool watch_touch_read(uint16_t *x, uint16_t *y)
{
    /* One burst reads TD_STATUS and the first point from the same report. */
    uint8_t data[5];
    if (HAL_I2C_Mem_Read(&hi2c1, 0x38U << 1, 0x02, I2C_MEMADD_SIZE_8BIT,
                         data, sizeof(data), 10) != HAL_OK) return false;
    uint8_t points = data[0] & 0x0F;
    uint8_t event = data[1] >> 6;
    if (points == 0 || points > 2 || (event != 0 && event != 2)) return false;
    uint16_t raw_x = ((data[1] & 0x0F) << 8) | data[2];
    uint16_t raw_y = ((data[3] & 0x0F) << 8) | data[4];
    if (raw_x >= WATCH_HEIGHT || raw_y >= WATCH_WIDTH) return false;
    /* Inverse of LCD_LANDSCAPE, from native portrait to LVGL coordinates. */
    *x = WATCH_WIDTH - 1 - raw_y;
    *y = raw_x;
    return true;
}
