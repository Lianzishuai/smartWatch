/* ESP8266 AT 指令集 V3.0.1 第 5.2.28、5.2.29 节。
 * 字节流解析、日期校验、重试和定时调度独立于 HAL，方便主机测试和移植。 */
#include "wifi_rtc.h"
#include <string.h>

bool clock_valid(const clock_time_t *t)
{
    static const unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (!t || t->year < 2000 || t->year > 2099 || t->month < 1 || t->month > 12 ||
        t->hour > 23 || t->minute > 59 || t->second > 59 || t->day == 0) return false;
    /* RTC 只使用 2000 至 2099 年，此区间的闰年可直接按 4 判断。 */
    return t->day <= days[t->month-1] + (t->month == 2 && t->year % 4 == 0);
}

unsigned clock_weekday(const clock_time_t *t)
{
    static const unsigned before[] = {0,31,59,90,120,151,181,212,243,273,304,334};
    if (!clock_valid(t)) return 0;
    unsigned y = t->year - 2000;
    unsigned days = y*365 + (y+3)/4 + before[t->month-1] + t->day-1;
    if (t->month > 2 && y % 4 == 0) ++days;
    return (days+5)%7+1;  /* 2000 年 1 月 1 日为星期六 */
}

static bool digits(const char *s, unsigned n, unsigned *value)
{
    unsigned v = 0;
    for (unsigned i=0; i<n; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = 10*v + (unsigned)(s[i]-'0');
    }
    *value = v;
    return true;
}

static bool hms(const char *s, clock_time_t *t)
{
    return s[2]==':' && s[5]==':' && digits(s,2,&t->hour) &&
           digits(s+3,2,&t->minute) && digits(s+6,2,&t->second);
}

/* 兼容个位日期前补空格、补零和不补位的固件。拒绝 1970 等未同步默认值。 */
static bool parse_network_time(const char *s, clock_time_t *out)
{
    static const char *const months[] = {"Jan","Feb","Mar","Apr","May","Jun",
                                         "Jul","Aug","Sep","Oct","Nov","Dec"};
    static const char *const weekdays[] = {"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
    while (*s == ' ') ++s;
    if (strlen(s) < 23 || s[3]!=' ' || s[7]!=' ') return false;
    clock_time_t t = {0};
    for (unsigned i = 0; i < 12; ++i)
        if (memcmp(s+4,months[i],3)==0) t.month = i+1;
    const char *p = s+8;
    while (*p==' ') ++p;
    size_t len = strlen(p);
    if (len != 15 && len != 16) return false;
    unsigned n = (unsigned)len - 14;
    if (!digits(p,n,&t.day) || p[n]!=' ') return false;
    p += n+1;
    if (!hms(p,&t) || p[8]!=' ' || !digits(p+9,4,&t.year) || t.year < 2024 ||
        !clock_valid(&t) || memcmp(s,weekdays[clock_weekday(&t)-1],3)) return false;
    *out = t;
    return true;
}

static void retry(wifi_rtc_t *w, net_error_t reason, uint32_t now)
{
    w->phase = NET_RETRY;
    w->error = reason;
    w->got_time = false;
    if (reason != NET_SNTP_ERROR && reason != NET_BAD_TIME && reason != NET_RTC_ERROR)
        w->connected = false;
    w->deadline = now + (w->connected ? 30000U : 5000U);
}

void wifi_rtc_link_error(wifi_rtc_t *w, uint32_t now)
{
    w->length = 0;
    w->skip_line = false;
    retry(w,NET_UART_ERROR,now);
}

void wifi_rtc_init(wifi_rtc_t *w, net_io_t io, uint32_t now)
{
    *w = (wifi_rtc_t){.io=io, .phase=NET_BOOT, .deadline=now+1200U};
}

static void issue(wifi_rtc_t *w, net_phase_t phase, uint32_t now)
{
    const char *cmd;
    unsigned timeout = 2500;
    switch (phase) {
    case NET_AT:      cmd="AT\r\n"; break;
    case NET_ECHO:    cmd="ATE0\r\n"; break;
    case NET_STATION: cmd="AT+CWMODE=1\r\n"; break;
    case NET_JOIN:    cmd=w->io.join_command; timeout=25000; break;
    case NET_SNTP:
        /* 时区由模块处理，STM32 直接存北京时间，避免重复加八小时。 */
        cmd="AT+CIPSNTPCFG=1,8,\"ntp.aliyun.com\",\"ntp.tencent.com\",\"ntp.sjtu.edu.cn\"\r\n";
        w->attempts=0;
        break;
    case NET_QUERY:
        cmd="AT+CIPSNTPTIME?\r\n";
        w->got_time=false;
        ++w->attempts;
        break;
    default: return;
    }
    w->phase = phase;
    w->deadline = now+timeout;
    if (!cmd || !w->io.send || !w->io.send(cmd)) retry(w,NET_UART_ERROR,now);
}

static void wait_time(wifi_rtc_t *w, uint32_t now)
{
    /* 配置成功不代表已校时。等待 SNTP 有效回复，最多连续查询十次。 */
    if (w->attempts >= 10) retry(w,NET_BAD_TIME,now);
    else {
        w->phase = NET_WAIT_TIME;
        w->deadline = now+2000U;
    }
}

void wifi_rtc_poll(wifi_rtc_t *w, uint32_t now)
{
    if ((int32_t)(now-w->deadline) < 0) return;
    switch (w->phase) {
    case NET_BOOT:
    case NET_RETRY:
        w->error=NET_NO_ERROR;
        w->length=0;
        w->skip_line=false;
        issue(w,w->connected ? NET_SNTP : NET_AT,now);
        break;
    case NET_WAIT_TIME: issue(w,NET_QUERY,now); break;
    case NET_ONLINE: issue(w,NET_SNTP,now); break;
    case NET_JOIN: retry(w,NET_JOIN_FAILED,now); break;
    default: retry(w,NET_NO_MODULE,now); break;
    }
}

static void handle_line(wifi_rtc_t *w, const char *s, uint32_t now)
{
    if (!strcmp(s,"ready") && w->phase != NET_BOOT) {
        wifi_rtc_init(w,w->io,now);
        return;
    }
    if (!strcmp(s,"WIFI DISCONNECT")) {
        /* 切换接入点时模块可能先主动断开原网络。 */
        if (w->connected) retry(w,NET_LOST,now);
        return;
    }
    if (w->phase == NET_BOOT || w->phase == NET_ONLINE ||
        w->phase == NET_RETRY || w->phase == NET_WAIT_TIME) return;
    const char prefix[] = "+CIPSNTPTIME:";
    if (w->phase == NET_QUERY && !strncmp(s,prefix,sizeof(prefix)-1)) {
        w->got_time = parse_network_time(s+sizeof(prefix)-1,&w->candidate);
        return;
    }
    if (!strcmp(s,"ERROR") || !strcmp(s,"FAIL") || !strncmp(s,"busy ",5)) {
        retry(w, w->phase == NET_JOIN ? NET_JOIN_FAILED :
                 (w->phase==NET_SNTP || w->phase==NET_QUERY) ? NET_SNTP_ERROR : NET_NO_MODULE,now);
        return;
    }
    if (strcmp(s,"OK")) return;
    switch (w->phase) {
    case NET_AT: issue(w,NET_ECHO,now); break;
    case NET_ECHO: issue(w,NET_STATION,now); break;
    case NET_STATION: issue(w,NET_JOIN,now); break;
    case NET_JOIN:
        w->connected=true;
        issue(w,NET_SNTP,now);
        break;
    case NET_SNTP: wait_time(w,now); break;
    case NET_QUERY:
        if (!w->got_time) wait_time(w,now);
        else if (!w->io.save || !w->io.save(&w->candidate)) retry(w,NET_RTC_ERROR,now);
        else {
            w->phase=NET_ONLINE;
            w->error=NET_NO_ERROR;
            w->deadline=now+3600000U;
        }
        break;
    default: break;
    }
}

void wifi_rtc_feed(wifi_rtc_t *w, uint8_t ch, uint32_t now)
{
    /* 串口可能分包或粘包。丢弃整个超长行，不把截断的行尾误当成 OK。 */
    if (ch == '\r' || ch == '\n') {
        if (!w->skip_line && w->length) {
            w->line[w->length]=0;
            handle_line(w,w->line,now);
        }
        w->length=0;
        w->skip_line=false;
    } else if (ch < 32 || ch > 126 || w->length+1 >= sizeof(w->line)) {
        w->skip_line=true;
    } else if (!w->skip_line) w->line[w->length++]=(char)ch;
}
