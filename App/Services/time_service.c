#include "watch_services.h"

static wifi_rtc_t net;
static ClockData clock_state;
static bool initialized;
static uint32_t last_read;

/* 仅在这个任务内解析串口、更新日历。自动重连期间保留原先的走时。 */
void clock_tick(uint32_t now)
{
    if (!initialized) {
        wifi_rtc_init(&net,board_network(),now);
        initialized=true;
        last_read=now-200;
    }
    net_phase_t before=net.phase;
    WatchCmd cmd;
    while (watch_next(CLOCK_QUEUE,&cmd)) {
        if (net.phase==NET_ONLINE || net.phase==NET_RETRY || net.phase==NET_BOOT)
            net.deadline=now;
    }
    for (unsigned i=0;i<512;i++) {
        int c=board_wifi_read();
        if (c==-2) wifi_rtc_link_error(&net,now);
        if (c<0) break;
        wifi_rtc_feed(&net,(uint8_t)c,now);
    }
    wifi_rtc_poll(&net,now);
    clock_state.connected=net.connected;
    clock_state.udp=net.udp;
    clock_state.rtc_error=net.error==NET_RTC_ERROR;
    clock_state.syncing=net.phase!=NET_RETRY && net.phase!=NET_ONLINE;
    clock_state.failed=net.phase==NET_RETRY;
    if (now-last_read>=200 || (before!=NET_ONLINE && net.phase==NET_ONLINE)) {
        last_read=now;
        clock_time_t t;
        clock_state.valid=clock_store_read(&t);
        if (clock_state.valid) {
            clock_state.date=t.year*10000+t.month*100+t.day;
            clock_state.seconds=t.hour*3600+t.minute*60+t.second;
            clock_state.updated=now;
        }
    }
    publish_clock(&clock_state);
}
