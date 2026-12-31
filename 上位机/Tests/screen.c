/* PC 测试复用实际 LVGL、LCD 驱动、镜像编码和鼠标输入。 */
#include "app_freertos.h"
#include "watch_display.h"
#include "watch_link.h"
#include "watch_ui.h"
#include "lvgl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static uint8_t lcd[240][320][2], rx[256];
static int x0,y0,cols,rows,dc,cmd,ticks,bright,nin,touch;
static FILE *trace;
int hspi1,hi2c1;
uint32_t xTaskGetTickCount(void){ return ticks; }
void osDelay(uint32_t t){ ticks+=t; }
void Error_Handler(void){ abort(); }
void HAL_GPIO_WritePin(int port,int pin,int value) {
    if(pin==LCD_DC_Pin) dc=value;
}
int HAL_SPI_Transmit(int *spi,const uint8_t *buf,uint16_t n,int timeout){
    assert(spi==&hspi1);
    if(!dc){assert(n==1);cmd=*buf;return 0;}
    if(cmd==0x2A || cmd==0x2B){
        assert(n==4); int a=buf[0]*256+buf[1], b=buf[2]*256+buf[3];
        assert(b>=a && b<(cmd==0x2A?320:240));
        if(cmd==0x2A){cols=b-a+1;x0=a;}else{rows=b-a+1;y0=a;}
    }
    if(cmd==0x2C){
        assert(n==cols*rows*2);
        for(int y=0;y<rows;y++) memcpy(lcd[y0+y][x0],buf+cols*y*2,cols*2);
    }
    return 0;
}
int HAL_I2C_Mem_Read(int *i,int addr,int reg,int type,uint8_t *data,int n,int timeout){
    assert(i==&hi2c1 && addr==0x70 && reg==2 && n==5 && type==1);
    uint8_t points[][5]={{0},{1,0,126,0,159}};
    memcpy(data,points[touch],5);
    return 0;
}
void board_lock(void){}
void board_unlock(void){}
void board_pwm(uint8_t p){ bright=p; }
bool board_can_send(void){return true;}
bool board_send(uint8_t *data, uint16_t n){
    assert(trace && fwrite(data,1,n,trace)==n); return true;
}
int board_get_byte(void){
    if(!nin)return -1;
    int v=rx[0]; memmove(rx,rx+1,--nin);return v;
}
void advance(int ms){
    for(int i=0;i<ms;i++){
        ticks++;
        if(ticks%5==0){watch_ui_sync(); lv_timer_handler();}
        link_poll(ticks);
    }
}
void send_cmd(const char *path) {
    FILE *f=fopen(path,"rb");assert(f);
    nin=fread(rx,1,sizeof rx,f);fclose(f);
}
void save(const char *path){
    FILE *f=fopen(path,"wb"); assert(f);
    fwrite(lcd,1,sizeof lcd,f);fclose(f);
    printf("%s : %ld serial bytes, brightness %d%%\n",path,ftell(trace),bright);
    fclose(trace);
}
int main(void){
    watch_ui_init();advance(200); assert(bright==75);
    lv_obj_t *label=lv_obj_get_child(lv_scr_act(),1);
    trace=fopen("first.bin","wb");send_cmd("connect.cmd"); advance(320);save("first.lcd");
    trace=fopen("click.bin","wb");send_cmd("click.cmd");advance(600);
    assert(!strcmp(lv_label_get_text(label),"Taps: 1")); save("click.lcd");
    trace=fopen("drag.bin","wb");
    send_cmd("press.cmd");advance(90);send_cmd("move.cmd");advance(90);
    send_cmd("release.cmd");advance(320);assert(bright>=17 && bright<=23);save("drag.lcd");
    trace=fopen("dim.bin","wb");send_cmd("dim.cmd");advance(450);
    assert(bright==42);save("dim.lcd");
    trace=fopen("touch.bin","wb");touch=1;advance(90);touch=0;advance(350);
    assert(!strcmp(lv_label_get_text(label),"Taps: 2"));save("touch.lcd");
    trace=fopen("raw.bin","wb");
    uint8_t pattern[1024]; for(int j=0;j<1024;j++) pattern[j]=j;
    for(int y=0;y<16;y++)memcpy(lcd[y][0],pattern+y*64,64);
    link_capture(0,0,31,15,pattern);advance(10);save("raw.lcd");
    trace=fopen("loss.bin","wb");send_cmd("press.cmd");advance(600);
    uint16_t x,y; bool pressed;
    assert(!link_pointer(&x,&y,&pressed,ticks) || !pressed);
    fclose(trace);
    return 0;
}
