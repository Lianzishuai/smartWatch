/* 只替换总线和时间，固件实际驱动、算法、模型和页面全部参与测试。 */
#include "mock.h"
#include "clock_store.h"
#include "i2c.h"
#include <math.h>

unsigned als=143, motors;
bool no_finger,no_imu,no_ox,no_light,bad_crc,fifo_overflow,walking,disturb;
int motor;
static uint8_t fifo_cfg,spo2_cfg;
static unsigned ppg, sht_cmd;
static int timer_at;
static osTimerId_t timer;
static const char *response;
extern void mock_rtc_second(void);

int osTimerStart(osTimerId_t f,unsigned delay) {
    assert(motor && delay==200);timer=f;timer_at=ticks+delay;++motors;return osOK;
}
static void adc(uint8_t *d,unsigned x) {d[0]=x>>16;d[1]=x>>8;d[2]=x;}
int mock_mem_read(int addr,int reg,uint8_t *d,int n) {
    memset(d,0,n);
    switch(addr>>1) {
    case 0x69: return -1; /* 备用地址 */
    case 0x68: {
        if(no_imu) return -1;
        if(reg==0x75){ *d=0x68;return 0;}
        assert(reg==0x3b && n==14);
        int phase=ticks%600;
        int a=motor ? 23000 : walking && phase<100 ? 19661 : 16384;
        d[4]=a>>8;d[5]=a;
        return 0;
    }
    case 0x57:
        if(no_ox) return -1;
        if(reg==255) *d=0x15;
        else if(reg==0 && n==7){d[4]=4;d[5]=fifo_overflow;fifo_overflow=false;}
        else if(reg==7) {
            assert(n==24 && fifo_cfg==0x40 && spo2_cfg==0x2F);
            for(int i=0;i<4;i++) {
                double signal=sin(6.283185307179586*(ppg++%80)/80.0);
                if (disturb && ppg%25==0) signal=40;
                adc(d+6*i,80000+800*signal);adc(d+6*i+3,no_finger?120:100000+2000*signal);
            }
        }
        return 0;
    case 0x1e:
        if(no_light) return -1;
        if(reg==0) *d=3;
        if(reg==12) *d=als;
        if(reg==13) *d=als>>8;
        return 0;
    default:abort();
    }
}
int HAL_I2C_Mem_Write(int *i,int addr,int reg,int type,uint8_t *p,int n,int timeout) {
    assert(i==&hi2c1 && type==1 && n==1);
    if(addr==0x57*2 && reg==8) fifo_cfg=*p;
    if(addr==0x57*2 && reg==10) spo2_cfg=*p;
    if(addr==0x1e*2 && no_light)return -1;
    return 0;
}
int HAL_I2C_Master_Transmit(int *i,int a,uint8_t *p,int n,int t) {
    assert(i==&hi2c1 && a==0x80 && n==1);sht_cmd=*p;return 0;
}
int HAL_I2C_GetError(int *i){return 0;}
int HAL_I2C_Master_Receive(int *i,int addr,uint8_t *frame,int n,int t) {
    assert(i==&hi2c1 && addr==0x80 && n==3);
    unsigned raw=sht_cmd==0xf3?26800:33554;
    frame[0]=raw>>8;frame[1]=raw;
    uint8_t crc=0;
    for (int k=0;k<2;k++){
        crc^=frame[k];
        for(int b=0;b<8;b++) crc=(crc<<1)^((crc&128)?49:0);
    }
    frame[2]=bad_crc?crc^1:crc;
    return 0;
}

unsigned udp_test;
static uint8_t packet[48];
static int left;
static bool send_packet(const uint8_t *request,uint16_t n)
{
    assert(n==48 && request[0]==0x23);
    memset(packet,0,sizeof packet);
    packet[0]=0x24;packet[1]=2;
    packet[12]=10; packet[13]=13;
    memcpy(packet+24,request+40,8);
    if (udp_test==17) packet[24]^=1;
    uint32_t stamp=0xeed9a076U; /* 2026-12-26 02:09:58 UTC */
    for (int i=0;i<4;i++) packet[40+i]=stamp>>(24-8*i);
    response="\r\nSEND OK\r\n+IPD,48:";
    left=48;
    return true;
}
static bool send(const char *cmd)
{
    if (udp_test && strstr(cmd,"AT+CIPSNTPCFG")) {response="ERROR\r\n";return true;}
    if (strstr(cmd,"AT+CIPSEND=48")) {response="OK\r\n>";return true;}
    response=!strcmp(cmd,"AT+CIPSNTPTIME?\r\n") ?
        "+CIPSNTPTIME:Sat Dec 26 10:09:58 2026\r\nOK\r\n" : "OK\r\n";
    return true;
}
net_io_t board_network(void) {return (net_io_t){send,clock_store_save,"AT+CWJAP\r\n",send_packet};}
int board_wifi_read(void) {if (response && *response) return *response++; if(left) return packet[48-left--]; return -1;}
void mock_disconnect(void) {response="WIFI DISCONNECT\r\n";}
void mock_tick(int now)
{
    if (timer && now>=timer_at) {timer(NULL);timer=NULL;assert(!motor);}
    if (now%1000==0) mock_rtc_second();
    if (now%10==0) {clock_tick(now);environment_tick(now);}
    if (now%20==0) motion_tick(now);
    if (now%40==0) health_tick(now);
}
