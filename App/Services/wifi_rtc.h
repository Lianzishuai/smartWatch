#ifndef WIFI_RTC_H
#define WIFI_RTC_H

#include <stdint.h>
#include <stdbool.h>

/* RTC 只存北京时间。year 为四位年份，month 为 1..12，采用 24 小时制。 */
typedef struct {
    unsigned year, month, day, hour, minute, second;
} clock_time_t;
bool clock_valid(const clock_time_t *t);
unsigned clock_weekday(const clock_time_t *t); /* ISO 星期一为 1，星期日为 7 */

typedef enum {
    NET_BOOT, NET_AT, NET_ECHO, NET_STATION, NET_JOIN, NET_SNTP,
    NET_WAIT_TIME, NET_QUERY, NET_ONLINE, NET_RETRY, NET_MUX, NET_OPEN, NET_PROMPT, NET_REPLY
} net_phase_t;

typedef enum {
    NET_NO_ERROR, NET_NO_MODULE, NET_JOIN_FAILED, NET_LOST, NET_BAD_TIME,
    NET_SNTP_ERROR, NET_RTC_ERROR, NET_UART_ERROR, NET_UDP_ERROR
} net_error_t;

typedef struct {
    bool (*send)(const char *command);         /* 仅发给 UART5，不能回显到调试口 */
    bool (*save)(const clock_time_t *time);    /* 真正写入并验证 RTC 后才返回成功 */
    const char *join_command;
    bool (*send_packet)(const uint8_t *packet, uint16_t length);
} net_io_t;

typedef struct {
    net_io_t io;
    net_phase_t phase;
    net_error_t error;
    uint32_t deadline;
    unsigned attempts;
    bool connected, got_time;
    clock_time_t candidate;
    char line[160];
    unsigned length;
    bool skip_line;
    bool udp, receiving;
    unsigned server, received;
    uint8_t request[48], reply[48];
} wifi_rtc_t;

void wifi_rtc_init(wifi_rtc_t *w, net_io_t io, uint32_t now);
void wifi_rtc_poll(wifi_rtc_t *w, uint32_t now);
void wifi_rtc_feed(wifi_rtc_t *w, uint8_t ch, uint32_t now);
void wifi_rtc_link_error(wifi_rtc_t *w, uint32_t now);

#endif
