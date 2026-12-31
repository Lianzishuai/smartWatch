/* One LVGL screen owns drawing and input. Only taskLVGL touches this model. */
#include "model.h"
#include "pages.h"
#include "watch_ui.h"
#include "watch_link.h"
#include <stdlib.h>
#include <string.h>

static Watch w = { .page = HOME, .vibrate = true, .light = 65 };
static lv_point_t start;
static bool dragging, tracking, moved;
#ifdef UI_HOST_TEST
const Watch *test_watch(void) { return &w; }
#endif

static void dirty(int left, int top, int right, int bottom)
{
    lv_area_t a = {left, top, right, bottom};
    lv_obj_invalidate_area(lv_scr_act(), &a);
}

/* 日志仅由界面任务访问。偏移 0 跟随最新记录，翻看历史时锚定原来的首行。 */
static int drag_origin,thumb_grab;
static bool scroll_bar;

static void scroll_log(int offset)
{
    int limit=log_limit(&w);
    if (offset<0) offset=0;
    if (offset>limit) offset=limit;
    if (offset==w.log_offset) return;
    w.log_offset=(uint8_t)offset;
    dirty(18,32,302,205);
}

static void record(const char *event)
{
    w.log_head=(w.log_head+LOG_CAPACITY-1)%LOG_CAPACITY;
    char *row=w.log[w.log_head];
    unsigned sec=w.data.clock.seconds;
    if (!w.data.clock.valid) lv_snprintf(row,sizeof w.log[0],"--:--:--  %s",event);
    else lv_snprintf(row,sizeof w.log[0],"%02u:%02u:%02u  %s",sec/3600,sec/60%60,sec%60,event);
    if (w.log_count<LOG_CAPACITY) ++w.log_count;
    if (w.log_open) {
        if (w.log_offset && w.log_offset<log_limit(&w)) {
            ++w.log_offset;
            if (tracking && !scroll_bar) ++drag_origin;
        }
        dirty(18,32,302,205);
    }
}

static void show(Page p)
{
    static const char *const names[]={"主表盘","运动","运动中","血氧","环境","时间设置"};
    record(names[p]);
    w.page = p;
    lv_obj_invalidate(lv_scr_act());
}

static void slide(int direction)
{
    Page order[] = {HOME, SPORT, OXYGEN, ENV, CLOCK};
    if (w.data.motion.run != IDLE) order[1] = ACTIVE;
    for (int i = 0; i < 5; i++) {
        if (order[i] == w.page) {
            show(order[(i + 5 + direction) % 5]);
            break;
        }
    }
}

static void set_light(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    if (p != w.light) {
        w.light = p;
        link_dim(p);
        if (w.page == ENV) dirty(12, 139, 308, 220);
    }
}

static void request(WatchCmd cmd)
{
    if (!watch_request(cmd)) record("操作忙");
}

static void tap(int x, int y)
{
    if (w.page != HOME && x < 48 && y < 42) {
        show(HOME);
        return;
    }
    if (w.log_open) {
        if ((x>=247 && y<77) || y<27 || y>211) {
            w.log_open=false;
            dirty(10,23,319,232);
        }
        return;
    }
    switch (w.page) {
    case HOME:
        if (x>=174 && y<42) {
            w.log_open=true;
            w.log_offset=0;
            dirty(12,24,307,212);
            break;
        }
        if (y >= 177) show(w.data.motion.run == IDLE ? SPORT : ACTIVE);
        else if (x < 193) show(CLOCK);
        else if (y >= 110) show(OXYGEN);
        else if (y >= 40) show(ENV);
        break;
    case SPORT:
        if (y >= 101 && y < 154) {
            w.vibrate = !w.vibrate;
            record(w.vibrate ? "振动开" : "振动关");
            dirty(220, 108, 294, 147);
        } else if (y >= 159 && y < 226 && x >= 14 && x < 306) {
            request(w.vibrate ? START_VIBRATE : START);
        }
        break;
    case ACTIVE:
        if (y < 157 || y > 225 || x < 14 || x > 306) break;
        if (w.data.motion.run == SUMMARY) request(FINISH_RUN);
        else if (x < 155) request(w.data.motion.run==RUNNING ? PAUSE_RUN : RESUME_RUN);
        else if (x > 165) request(STOP_RUN);
        break;
    case OXYGEN:
        if (x>=154 && y>=166 && y<225) {
            record("重新测量");
            request(REMEASURE);
        }
        break;
    case ENV:
        if (y>=86 && y<=131) {
            w.automatic=!w.automatic && w.data.env.light_ok;
            record(!w.data.env.light_ok ? "光感离线" : w.automatic ? "自动亮度" : "手动亮度");
            w.light_at=w.now;
            dirty(10,88,310,219);
        }
        break;
    case CLOCK:
        if (y>=163 && y<=229 && !w.data.clock.syncing) {
            if (watch_request(SYNC_TIME)) {
                record("立即校时");
                w.sync_ack=true;
                w.sync_tap=lv_tick_get();
                dirty(10,163,310,230);
            } else record("操作忙");
        }
        break;
    default: break;
    }
}

static void pointer_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DRAW_MAIN_END) {
        draw_watch(lv_event_get_draw_ctx(e), &w);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) { tracking = dragging = false; return; }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED) return;
    lv_point_t pt;
    lv_indev_get_point(lv_indev_get_act(), &pt);
    if (code == LV_EVENT_PRESSED) {
        start = pt;
        drag_origin=w.log_offset;
        scroll_bar=w.log_open && pt.x>=268 && pt.y>=LOG_TOP && pt.y<LOG_TOP+LOG_TRACK;
        if (scroll_bar) {
            thumb_grab=pt.y-log_thumb_y(&w);
            if (thumb_grab<0 || thumb_grab>=log_thumb(&w)) thumb_grab=log_thumb(&w)/2;
        }
        tracking = true;
        moved = false;
        dragging = w.page == ENV && pt.y >= 174 && pt.y < 228;
    }
    if (!tracking) return;
    int dx = pt.x - start.x, dy = pt.y - start.y;
    if (abs(dx) > 14 || abs(dy) > 14) moved = true;
    if (w.log_open) {
        if (scroll_bar && log_limit(&w)) {
            int range=LOG_TRACK-log_thumb(&w);
            scroll_log(((pt.y-LOG_TOP-thumb_grab)*log_limit(&w)+range/2)/range);
        } else if (moved && start.y>=72 && start.y<208 && abs(dy)>abs(dx)) {
            int rows=(abs(dy)+LOG_ROW_HEIGHT/2)/LOG_ROW_HEIGHT;
            scroll_log(drag_origin+(dy<0 ? rows : -rows));
        }
        if (code==LV_EVENT_RELEASED) {
            tracking=false;
            if (!moved && !scroll_bar) tap(start.x,start.y);
        }
        return;
    }
    if (dragging && !w.automatic) set_light(((pt.x - 28) * 100 + 132) / 264);
    if (code != LV_EVENT_RELEASED) return;
    tracking = false;
    if (dragging && !w.automatic) record("手动亮度");
    if (!dragging) {
        if (abs(dx) >= 48 && abs(dx) > abs(dy)) slide(dx < 0 ? 1 : -1);
        else if (!moved) tap(start.x, start.y);
    }
    dragging = false;
}

/* UI 只读取快照。先比较再绘制，表盘秒针更新不会刷新整屏。 */
static void log_changes(const watch_data_t *a, const watch_data_t *b)
{
    if (a->motion.online!=b->motion.online) record(b->motion.online ? "计步就绪" : "计步离线");
    if (a->env.climate_ok!=b->env.climate_ok) record(b->env.climate_ok ? "温湿度就绪" : "温湿度离线");
    if (a->env.light_ok!=b->env.light_ok) record(b->env.light_ok ? "光感就绪" : "光感离线");
    if (a->clock.connected!=b->clock.connected) record(b->clock.connected ? "无线已连接" : "无线断开");
    if (a->clock.syncing && !b->clock.syncing) record(b->clock.failed ? "校时失败" : "校时完成");
    if (a->health.state!=b->health.state) {
        if (b->health.state==SIGNAL_OK) record("测量完成");
        if (b->health.state==NO_SENSOR) record("血氧离线");
        if (a->health.state==NO_SENSOR) record("血氧就绪");
    }
    if (!a->motion.motor && b->motion.motor) record("开始振动");
}

static void update_motion(const MotionData *a, const MotionData *b)
{
    if (a->run!=b->run) {
        if (b->run==RUNNING && a->run==IDLE) show(ACTIVE);
        else if (b->run==IDLE) show(HOME);
        else {
            record(b->run==SUMMARY ? "运动小结" : b->run==PAUSED ? "暂停" : "继续");
            if (w.page==ACTIVE) lv_obj_invalidate(lv_scr_act());
        }
    }
    if (w.page!=ACTIVE) return;
    bool on=b->run==RUNNING && (b->elapsed/500)%2==0;
    if (a->motor!=b->motor || w.blink!=on) dirty(201,0,310,39);
    w.blink=on;
    if (a->elapsed/1000!=b->elapsed/1000) dirty(18,43,301,103);
    if (a->session!=b->session) dirty(10,101,310,145);
}

void watch_ui_sync(void)
{
    watch_data_t last=w.data;
    watch_data_t *d=&w.data;
    w.now=lv_tick_get();
    if (w.sync_ack && w.now-w.sync_tap>=600U) {
        w.sync_ack=false;
        if (w.page==CLOCK) dirty(10,163,310,230);
    }
    watch_snapshot(d);
    log_changes(&last,d);
    /* 启动时未应答的器件没有从在线变为离线的状态跳变。 */
    static bool boot_checked;
    if (!boot_checked && w.now>=2000U) {
        boot_checked=true;
        if (!d->motion.online) record("计步离线");
        if (!d->env.climate_ok) record("温湿度离线");
        if (!d->env.light_ok) record("光感离线");
        if (d->health.state==NO_SENSOR) record("血氧离线");
    }
    update_motion(&last.motion,&d->motion);
    bool clock_changed=last.clock.seconds!=d->clock.seconds || last.clock.valid!=d->clock.valid;
    bool climate=last.env.degrees!=d->env.degrees || last.env.humidity!=d->env.humidity ||
                 last.env.climate_ok!=d->env.climate_ok;
    bool health=last.health.state!=d->health.state || last.health.oxygen!=d->health.oxygen || last.health.pulse!=d->health.pulse;
    bool walked=last.motion.today!=d->motion.today || last.motion.online!=d->motion.online;
    if (w.page==HOME) {
        if (clock_changed) dirty(36,24,175,165);
        if (last.clock.connected!=d->clock.connected) dirty(273,6,311,38);
        if (climate) dirty(196,44,308,106);
        if (health) dirty(196,112,308,174);
        if ((last.health.state==RECHECK)!=(d->health.state==RECHECK)) dirty(188,6,270,36);
        if (walked) dirty(80,180,319,230);
    } else if (w.page==SPORT && walked) dirty(10,42,314,104);
    else if (w.page==CLOCK) {
        if (clock_changed) dirty(10,42,310,97);
        if (last.clock.udp!=d->clock.udp || last.clock.rtc_error!=d->clock.rtc_error ||
            last.clock.syncing!=d->clock.syncing || last.clock.failed!=d->clock.failed ||
            last.clock.connected!=d->clock.connected || last.clock.valid!=d->clock.valid)
            dirty(10,90,310,230);
    } else if (w.page==OXYGEN) {
        if (health) { dirty(110,0,319,39); dirty(6,49,314,230); }
        else if (memcmp(last.health.wave,d->health.wave,sizeof d->health.wave)) dirty(160,58,305,113);
    } else if (w.page==ENV && (climate || last.env.light_ok!=d->env.light_ok)) dirty(10,43,310,133);

    if (link_take_dim()) {
        record("电脑亮度");
        w.automatic=false;
        w.light=link_brightness();
        if (w.page==ENV) dirty(12,87,307,220);
    }
    if (w.automatic && !d->env.light_ok) {
        w.automatic=false; /* 故障时保持当前背光，可直接手调 */
        if (w.page==ENV) dirty(10,88,310,223);
    }
    if (w.automatic && w.now-w.light_at>=50U) {
        int diff=(int)d->env.target-w.light;
        set_light(w.light+(diff>3 ? 3 : diff< -3 ? -3 : diff));
        w.light_at=w.now;
    }

}

void pages_init(void)
{
    w.now = lv_tick_get();
    record("界面启动");
    lv_obj_t *screen = lv_scr_act();
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_add_event_cb(screen, pointer_event, LV_EVENT_ALL, NULL);
}
