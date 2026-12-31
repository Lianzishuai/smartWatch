/* LVGL 8 immediate drawing in the screen's draw callback. No full-screen canvas. */
#include "model.h"
#include "assets.h"
#include <string.h>
#ifdef UI_HOST_TEST
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#endif

enum { BLACK=0, WHITE=0xffffff, GREEN=0xb6ff00, ON=0x69f000, GRAY=0x68676a,
       RED=0xff747e, GOLD=0xffbf00, CYAN=0x00ddff, PANEL=0x101010, EDGE=0x45454d };
static lv_draw_ctx_t *dc;

static void rect(int x, int y, int width, int height, int radius, unsigned color, int border)
{
    lv_area_t a = {x,y,x+width-1,y+height-1};
    if (width < 1 || height < 1 || !_lv_area_is_on(&a,dc->clip_area)) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.radius = radius;
    d.border_width = border;
    d.border_color = lv_color_hex(EDGE);
    lv_draw_rect(dc,&d,&a);
}

static void line(int x, int y, int x2, int y2, int width, unsigned color, bool rounded)
{
    lv_point_t a={x,y}, b={x2,y2};
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.width=width;
    d.color=lv_color_hex(color);
    d.round_start=d.round_end=rounded;
    lv_draw_line(dc,&d,&a,&b);
}

static void icon(const lv_img_dsc_t *img, int x, int y, unsigned color)
{
    lv_area_t a={x,y,x+img->header.w-1,y+img->header.h-1};
    if (!_lv_area_is_on(&a,dc->clip_area)) return;
    lv_draw_img_dsc_t d;
    lv_draw_img_dsc_init(&d);
    d.recolor=lv_color_hex(color);
    d.recolor_opa=LV_OPA_COVER;
    lv_draw_img(dc,&d,&a,img);
}

/* 表盘和时间设置页共用连接状态，联网后即变绿，无需等待 RTC 校准。 */
static void wifi_icon(int x, int y, bool connected)
{
    icon(&ic_wifi,x,y,connected ? GREEN : GRAY);
}

static int width(const lv_font_t *font, const char *s)
{
    return lv_txt_get_width(s,strlen(s),font,0,LV_TEXT_FLAG_NONE);
}

static void text(int cx, int cy, const lv_font_t *font, unsigned color, const char *s)
{
    int top=cy-font->line_height/2;
    if (top>dc->clip_area->y2 || top+font->line_height<dc->clip_area->y1) return;
    int len=width(font,s);
    lv_area_t a={cx-len/2,top,cx-len/2+len+2,top+font->line_height-1};
#ifdef UI_HOST_TEST
    uint32_t pos=0;
    while (s[pos]) {
        uint32_t c=_lv_txt_encoded_next(s,&pos);
        lv_font_glyph_dsc_t g;
        if (!lv_font_get_glyph_dsc(font,&g,c,0) || g.is_placeholder) {
            fprintf(stderr,"Missing U+%04X in %s\n",(unsigned)c,s);
            abort();
        }
    }
    assert(a.x1>=0 && a.x2<=322);
#endif
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.color=lv_color_hex(color);
    d.font=font;
    lv_draw_label(dc,&d,&a,s,NULL);
}

static void total_steps(int x, int y, const MotionData *motion, bool big)
{
    char n[20];
    uint32_t steps=motion->today;
    if (!motion->online && !steps) strcpy(n,"--");
    else if (steps>=1000) lv_snprintf(n,sizeof n,"%lu,%03lu",(unsigned long)(steps/1000),(unsigned long)(steps%1000));
    else lv_snprintf(n,sizeof n,"%lu",(unsigned long)steps);
    const lv_font_t *f=big ? &ui44 : &ui30;
    if (width(f,n) > (big ? 161 : 110)) f=big ? &ui30 : &ui24;
    const lv_font_t *label=big ? &ui24 : &ui21;
    int half=width(f,n)/2, size=big ? 24 : 21;
    text(x-half-size-9,y,label,WHITE,"累计");
    text(x,y,f,motion->online ? WHITE : GRAY,n);
    text(x+half+size/2+9,y,label,WHITE,"步");
}

static void header(Page p, const char *title)
{
    line(27,11,17,21,4,WHITE,true);
    line(17,21,27,31,4,WHITE,true);
    if (p==SPORT) icon(&ic_run,46,5,GREEN);
    text((p==SPORT ? 89 : 44)+width(&ui24,title)/2,20,&ui24,WHITE,title);
    rect(11,40,298,1,0,0x66666e,0);
}

static void toggle(int x,int y,bool on)
{
    rect(x,y,60,27,14,on ? ON : GRAY,0);
    rect(x+(on ? 34 : 2),y+2,24,23,12,WHITE,0);
}

static void spoke(int degrees,int inner,int outer,int weight,unsigned color,bool rounded)
{
    int dx=lv_trigo_sin(degrees), dy=-lv_trigo_sin(degrees+90);
    line(105+dx*inner/32767,94+dy*inner/32767,105+dx*outer/32767,94+dy*outer/32767,
         weight,color,rounded);
}

static void climate_text(const EnvData *e, bool humidity, int x,int y)
{
    char s[16];
    if (!e->climate_ok) strcpy(s,humidity ? "--%" : "--°C");
    else if (humidity) lv_snprintf(s,sizeof s,"%u%%",(unsigned)e->humidity);
    else lv_snprintf(s,sizeof s,"%d°C",e->degrees);
    text(x,y,&ui21,WHITE,s);
}

/* 心率和血氧独立判定。硬件离线时优先提示故障。 */
static const char *pulse_signal(const HealthData *h)
{
    if (h->state==NO_SENSOR) return "血氧离线";
    if (h->state==NO_FINGER) return "未按上";
    if (h->state==COLLECTING || h->state==CHECKING) return "采集中";
    if (h->state==RECHECK) return "重新确认";
    return h->state==SIGNAL_OK ? "正常" : "不稳定";
}

static void home(const Watch *w)
{
    if (dc->clip_area->x1 < 185 && dc->clip_area->y1 < 175) {
        for (int i=0;i<60;i++) spoke(i*6,i%5 ? 74 : 72,79,i%5 ? 2 : 4,WHITE,false);
        text(105,37,&ui24,WHITE,"12");
        text(164,94,&ui24,WHITE,"3");
        text(105,150,&ui24,WHITE,"6");
        text(48,94,&ui24,WHITE,"9");
        if (!w->data.clock.valid) {
            /* 灰色静态示意，避免把未经校准的时间当作当前时间。 */
            spoke(300,0,44,8,GRAY,true);
            spoke(60,0,58,5,GRAY,true);
            spoke(0,0,32,2,GRAY,true);
            rect(100,89,11,11,6,GRAY,0);
            text(105,119,&ui18,GOLD,"待校时");
        } else {
        unsigned sec=w->data.clock.seconds;
        spoke(sec/120%360,8,51,9,WHITE,true);
        spoke(sec/10%360,8,65,5,WHITE,true);
        spoke(sec%60*6,0,57,2,0xff1717,true);
        rect(99,88,13,13,7,0xff1010,0);
        }
    }
    if (w->data.health.state==RECHECK)
        text(228,21,&ui18,GOLD,"重新确认");
    wifi_icon(276,11,w->data.clock.connected);
    rect(196,44,112,62,10,PANEL,1);
    icon(&ic_temp,209,47,GOLD);
    icon(&ic_water,209,76,CYAN);
    climate_text(&w->data.env,false,269,59);
    climate_text(&w->data.env,true,270,88);
    rect(196,112,112,62,10,PANEL,1);
    icon(&ic_heart,202,116,RED);
    char s[24];
    if (w->data.health.pulse) lv_snprintf(s,sizeof s,"%d bpm",w->data.health.pulse);
    else strcpy(s,pulse_signal(&w->data.health));
    text(270,129,&ui18,WHITE,s);
    rect(209,147,18,18,9,RED,0);
    rect(213,151,10,10,5,PANEL,0);
    text(232,160,&ui18,RED,"2");
    if (w->data.health.oxygen) lv_snprintf(s,sizeof s,"%d%%",w->data.health.oxygen);
    else strcpy(s,"--%");
    text(273,156,&ui21,WHITE,s);
    icon(&ic_feet,48,184,GREEN);
    total_steps(208,202,&w->data.motion,false);
}

static void sport(const Watch *w)
{
    header(SPORT,"运动");
    total_steps(182,75,&w->data.motion,true);
    rect(17,106,286,42,11,PANEL,1);
    icon(&ic_vibe,32,113,WHITE);
    text(136,126,&ui18,WHITE,"开始时振动");
    toggle(230,113,w->vibrate);
    rect(17,161,286,62,15,GREEN,0);
    icon(&ic_play,69,176,BLACK);
    text(185,190,&ui30,BLACK,"开始运动");
}

static void clock_text(uint32_t ms, int cy)
{
    char buf[20];
    unsigned t=ms/1000;
    lv_snprintf(buf,sizeof buf,"%02u:%02u:%02u",t/3600,t/60%60,t%60);
    text(160,cy,&ui48,WHITE,buf);
}

static void active(const Watch *w)
{
    bool done=w->data.motion.run==SUMMARY, pause=w->data.motion.run==PAUSED;
    header(ACTIVE,done ? "运动小结" : pause ? "已暂停" : "运动中");
    if (!done && !pause && w->blink) rect(285,11,19,19,10,GREEN,0);
    if (w->data.motion.motor) icon(&ic_vibe,218,6,GREEN);
    clock_text(w->data.motion.elapsed,77);
    char s[30];
    uint32_t steps=w->data.motion.session;
    if (steps>=1000) lv_snprintf(s,sizeof s,"本次 %lu,%03lu 步",(unsigned long)(steps/1000),(unsigned long)(steps%1000));
    else lv_snprintf(s,sizeof s,"本次 %lu 步",(unsigned long)steps);
    int len=width(&ui24,s);
    icon(&ic_feet,160-(len+56)/2,104,GREEN);
    text(188,121,&ui24,WHITE,s);
    if (done) {
        rect(17,162,286,59,15,GREEN,0);
        text(160,190,&ui30,BLACK,"完成");
    } else {
        rect(17,162,136,59,15,pause ? GREEN : GOLD,0);
        if (pause) icon(&ic_play,70,175,BLACK);
        else {
            rect(71,175,10,32,3,BLACK,0);
            rect(90,175,10,32,3,BLACK,0);
        }
        rect(167,162,136,59,15,RED,0);
        rect(220,176,30,30,2,BLACK,0);
    }
}

static void oxygen(const Watch *w)
{
    header(OXYGEN,"血氧");
    const HealthData *h=&w->data.health;
    text(177,20,&ui18,WHITE,"测量信号");
    text(268,20,&ui18,h->state==SIGNAL_OK ? GREEN : (h->state==NO_FINGER ? GRAY : GOLD),pulse_signal(h));
    lv_point_t center={81,128};
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.width=13;
    d.color=lv_color_hex(EDGE);
    lv_draw_arc(dc,&d,&center,69,0,360);
    d.color=lv_color_hex(RED);
    d.rounded=true;
    if (w->data.health.oxygen) lv_draw_arc(dc,&d,&center,69,278,(278+w->data.health.oxygen*344/100)%360);
    char s[16];
    if (w->data.health.oxygen) lv_snprintf(s,sizeof s,"%d%%",w->data.health.oxygen);
    else strcpy(s,"--%");
    text(81,117,&ui44,WHITE,s);
    icon(&ic_drop,69,147,RED);
    rect(158,57,148,57,10,PANEL,1);
    const int8_t *wave=w->data.health.wave;
    for (int i=0;i<45;i++)
        line(166+i*3,85-wave[i],169+i*3,85-wave[i+1],3,RED,true);
    icon(&ic_heart,164,129,RED);
    if (w->data.health.pulse) lv_snprintf(s,sizeof s,"%d bpm",w->data.health.pulse);
    else strcpy(s,"-- bpm");
    text(254,140,&ui24,WHITE,s);
    rect(158,171,148,49,13,GREEN,0);
    text(232,194,&ui24,BLACK,"重新测量");
}

static void environment(const Watch *w)
{
    header(ENV,"环境");
    rect(14,46,292,36,10,PANEL,1);
    icon(&ic_temp,47,51,GOLD);
    climate_text(&w->data.env,false,111,63);
    icon(&ic_water,187,51,CYAN);
    climate_text(&w->data.env,true,255,63);
    rect(14,92,292,36,10,PANEL,1);
    text(78,109,&ui18,WHITE,w->data.env.light_ok ? "自动亮度" : "光感离线");
    toggle(224,97,w->automatic);
    rect(14,138,292,36,10,PANEL,1);
    text(78,155,&ui18,WHITE,"屏幕亮度");
    char s[12];
    lv_snprintf(s,sizeof s,"%d%%",w->light);
    text(258,155,&ui21,WHITE,s);
    int offset=(w->light*264+50)/100;
    rect(22,195,276,12,6,GRAY,0);
    rect(22,195,offset+6,12,6,GREEN,0);
    rect(15+offset,188,26,26,13,w->automatic ? 0xc4c5c7 : WHITE,0);
}

static void clock_page(const Watch *w)
{
    header(CLOCK,"时间设置");
    const ClockData *c=&w->data.clock;
    if (c->valid) clock_text(c->seconds*1000,71);
    else text(160,71,&ui48,WHITE,"--:--:--");
    wifi_icon(78,95,c->connected);
    text(184,105,&ui18,WHITE,c->connected ? "无线已连接" : c->syncing ? "无线连接中" : "无线未连接");
    icon(&ic_rtc,79,126,c->valid ? GREEN : GRAY);
    const char *status=c->syncing ? (c->udp && c->connected ? "兼容校时中" : "RTC 同步中") :
        c->rtc_error ? "RTC 写入失败" :
        c->failed && c->connected ? "网络取时失败" :
        !c->valid ? "RTC 待校时" : c->failed ? "RTC 走时中" : "RTC 已同步";
    text(186,140,&ui18,c->failed ? GOLD : WHITE,status);
    rect(15,167,290,59,15,GREEN,0);
    icon(&ic_sync,67,177,BLACK);
    if (w->sync_ack) text(192,195,&ui18,BLACK,"已请求校时");
    else if (c->syncing) text(192,195,&ui18,BLACK,"正在校时...");
    else text(192,195,&ui30,BLACK,"立即校时");
}

void draw_watch(lv_draw_ctx_t *ctx, const Watch *w)
{
    dc=ctx;
    switch (w->page) {
    case HOME: home(w); break;
    case SPORT: sport(w); break;
    case ACTIVE: active(w); break;
    case OXYGEN: oxygen(w); break;
    case ENV: environment(w); break;
    case CLOCK: clock_page(w); break;
    default: break;
    }
    if (w->log_open) {
        rect(14,26,292,184,14,0x141418,1);
        text(76,49,&ui18,GREEN,"运行日志");
        text(268,49,&ui18,WHITE,"关闭");
        rect(26,70,268,1,0,EDGE,0);
        char range[20];
        int end=w->log_offset+LOG_ROWS;
        if (end>w->log_count) end=w->log_count;
        lv_snprintf(range,sizeof range,"%d-%d / %d",w->log_offset+1,end,w->log_count);
        text(177,49,&ui18,0xb9bac2,range);
        for (int i=0;i<end-w->log_offset;i++) {
            const char *row=w->log[(w->log_head+w->log_offset+i)%LOG_CAPACITY];
            text(31+width(&ui18,row)/2,90+i*LOG_ROW_HEIGHT,&ui18,WHITE,row);
        }
        if (log_limit(w)) {
            rect(285,LOG_TOP,6,LOG_TRACK,3,EDGE,0);
            rect(284,log_thumb_y(w),8,log_thumb(w),4,GREEN,0);
        }
    }
    dc=NULL;
}
