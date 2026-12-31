#include "watch_link.h"
#include "watch_display.h"
#include <string.h>

/* 10 × 15 个小块。刷屏只复制有变化的像素，串口慢时同一区域自动合并。 */
enum { W = 32, H = 16, COLS = WATCH_WIDTH / W, COUNT = COLS * (WATCH_HEIGHT / H),
       RAW = W * H * 2 };
static uint8_t screen[COUNT][RAW];
static uint8_t dirty[COUNT], tile[RAW], tx[RAW + 10];
static volatile uint8_t light = 65;
static volatile bool ready, report, external_dim;

bool link_take_dim(void)
{
    board_lock();
    bool changed = external_dim;
    external_dim = false;
    board_unlock();
    return changed;
}
static bool online, restart;
static uint8_t cursor, serial_no;
static uint32_t active_at;

uint8_t link_brightness(void) { return light; }
void link_dim(uint8_t percent)
{
    if (percent > 100) return;
    board_lock();
    light = percent;
    if (ready) board_pwm(percent);
    report = true;
    board_unlock();
}

void link_first_frame(void)
{
    if (!ready) {
        ready = true;
        board_pwm(light);
    }
}

void link_capture(int x1, int y1, int x2, int y2, const uint8_t *p)
{
    if (x1 < 0 || y1 < 0 || x1 > x2 || y1 > y2 ||
        x2 >= WATCH_WIDTH || y2 >= WATCH_HEIGHT) return;
    for (unsigned y = y1; y <= (unsigned)y2; ++y) {
        for (unsigned x = x1; x <= (unsigned)x2; ) {
            int id = y / H * COLS + x / W;
            unsigned n = W - (x % W);
            if (n > x2 - x + 1) n = x2 - x + 1;
            uint8_t *d = screen[id] + ((y % H) * W + x % W) * 2;
            if (memcmp(d, p, n * 2)) {
                memcpy(d, p, n * 2);
                dirty[id] = 1;
            }
            p += n * 2;
            x += n;
        }
    }
}

/* 快速点击的按下和抬起要分别交给 LVGL。连续移动仅保留最新坐标。 */
typedef struct { uint16_t x, y; bool down; } Touch;
static Touch events[16], current;
static uint8_t head, count;
static uint32_t touched_at;
static bool remote;

static void release_mouse(void)
{
    board_lock();
    count = 0;
    if (remote) {
        events[head] = current;
        events[head].down = false;
        count = 1;
    }
    board_unlock();
}

static void pointer(uint16_t x, uint16_t y, bool down, uint32_t now)
{
    if (x >= WATCH_WIDTH || y >= WATCH_HEIGHT) return;
    board_lock();
    touched_at = now;
    uint8_t at = (head + count) % 16;
    /* Keep the initial press even if several moves arrive in one UART burst. */
    if (count && events[(at + 15) % 16].down == down &&
        (!down || (count >= 2 && events[(at + 14) % 16].down) || (count == 1 && remote)))
        at = (at + 15) % 16;
    else if (count == 16) { head = at; count = 1; }
    else ++count;
    events[at] = (Touch){ x, y, down };
    board_unlock();
}

bool link_pointer(uint16_t *x, uint16_t *y, bool *pressed, uint32_t now)
{
    /* LVGL 任务优先级较高，生产者在临界区内修改队列。失联时自动松手。 */
    if (count) {
        current = events[head];
        head = (head + 1) % 16;
        --count;
    } else if (!remote) return false;
    if ((int32_t)(now - touched_at) > 500) current.down = false;
    *x = current.x; *y = current.y;
    *pressed = remote = current.down;
    return true;
}

static uint16_t crc16(const uint8_t *p, int n)
{
    uint16_t c = 0xffff;
    while (n--) {
        c ^= (uint16_t)(*p++) << 8;
        for (int b = 0; b < 8; ++b) c = (c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1;
    }
    return c;
}
static uint16_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static bool send_packet(uint8_t type, int size)
{
    tx[0] = 0xa5; tx[1] = 0x5a; tx[2] = type;
    tx[3] = size; tx[4] = size >> 8;
    uint16_t c = crc16(tx + 2, size + 3);
    tx[5 + size] = c; tx[6 + size] = c >> 8;
    return board_send(tx, size + 7);
}

static void command(uint8_t type, const uint8_t *data, int n, uint32_t now)
{
    if (type == 1 && !n) {
        release_mouse();
        online = restart = true;
    } else if (!online) return;
    else if (type == 2 && !n) report = true;
    else if (type == 3 && n == 5 && data[0] <= 1)
        pointer(le16(data + 1), le16(data + 3), data[0], now);
    else if (type == 4 && n == 1 && data[0] <= 100) {
        board_lock();
        link_dim(data[0]);
        external_dim = true;
        board_unlock();
    }
    else if (type == 5 && !n) { online = false; release_mouse(); }
    else return;
    active_at = now;
}

static void receive_byte(uint8_t b, uint32_t now)
{
    static uint8_t buf[12];
    static int used;
    buf[used++] = b;
    while (used) {
        if (buf[0] == 0xa5 && (used < 2 || buf[1] == 0x5a)) {
            if (used < 5) return;
            int n = le16(buf + 3);
            if (n <= 5) {
                if (used < n + 7) return;
                if (le16(buf + n + 5) == crc16(buf + 2, n + 3)) {
                    command(buf[2], buf + 5, n, now);
                    used -= n + 7;
                    memmove(buf, buf + n + 7, used);
                    continue;
                }
            }
        }
        --used;
        memmove(buf, buf + 1, used);
    }
}

/* RLE 单元为 1 字节重复次数 + 高位在前的 RGB565。复杂图块回退原始格式。 */
static int encode(void)
{
    int len = 0;
    for (int i = 0; i < RAW; ) {
        int run = 1;
        while (run < 255 && i + run * 2 < RAW &&
               tile[i] == tile[i + run * 2] && tile[i+1] == tile[i + run * 2 + 1]) ++run;
        if (len + 3 >= RAW) {
            tx[7] = 0;
            memcpy(tx + 8, tile, RAW);
            return RAW;
        }
        tx[8 + len++] = run;
        tx[8 + len++] = tile[i]; tx[8 + len++] = tile[i+1];
        i += run * 2;
    }
    tx[7] = 1;
    return len;
}

void link_poll(uint32_t now)
{
    for (int i = 0; i < 256; ++i) {
        int b = board_get_byte();
        if (b < 0) break;
        receive_byte((uint8_t)b, now);
    }
    if (!online) return;
    if (now - active_at > 3000) { online = false; release_mouse(); return; }
    if (!ready || !board_can_send()) return;
    if (restart || report) {
        report = false;
        tx[5] = 1; tx[6] = light; tx[7] = restart;
        tx[8] = restart ? 0 : serial_no;
        if (!send_packet(0x81, 4)) { report = true; return; }
        if (restart) {
            memset(dirty, 1, sizeof dirty);
            cursor = serial_no = 0;
            restart = false;
        }
        return;
    }
    for (int i = 0; i < COUNT; ++i) {
        uint8_t id = cursor;
        cursor = (cursor + 1) % COUNT;
        if (!dirty[id]) continue;
        board_lock();
        memcpy(tile, screen[id], RAW);
        dirty[id] = 0;
        board_unlock();
        tx[5] = serial_no; tx[6] = id;
        if (!send_packet(0x82, 3 + encode())) {
            dirty[id] = 1;
            cursor = id;
        } else {
            ++serial_no;
        }
        return;
    }
}
