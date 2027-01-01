/* 单线程控制队列到达顺序，调用生产代码的调度、超时和完成逻辑。 */
#include "../../App/BSP/watch_board.c"
#include <stdio.h>
int hi2c1,hrtc;
static unsigned tick,calls;
uint32_t xTaskGetTickCount(void){return tick;}
void Error_Handler(void){abort();}
void osDelay(uint32_t ms){}
void HAL_GPIO_WritePin(int a,int b,int c){}
int osTimerStart(osTimerId_t a,unsigned b){return osOK;}
uint32_t HAL_RTCEx_BKUPRead(int *a,int b){return 0;}
void HAL_RTCEx_BKUPWrite(int *a,int b,uint32_t c){}
int HAL_I2C_Mem_Read(int *i,int a,int reg,int w,uint8_t *p,int n,int t)
{
    ++calls; memset(p,calls,n);return HAL_OK;
}
int HAL_I2C_Mem_Write(int *i,int a,int reg,int w,uint8_t *p,int n,int t){return -1;}
int HAL_I2C_Master_Receive(int *i,int a,uint8_t *p,int n,int t){return -1;}
int HAL_I2C_Master_Transmit(int *i,int a,uint8_t *p,int n,int t){return HAL_OK;}
int HAL_I2C_GetError(int *i){return HAL_I2C_ERROR_AF;}

static void put(osMessageQueueId_t q,unsigned id)
{
    Request *r=&slots[id];
    assert(osMessageQueuePut(q,&r,0,0)==osOK);
}
int main(void)
{
    board_services_init();
    put(normal,LIGHT); put(normal,CLIMATE);
    put(urgent,IMU); put(urgent,PULSE); put(urgent,TOUCH);
    uint8_t out[MAX_BYTES]={0};
    assert(board_touch_report(out)==false && !slots[TOUCH].pending);
    for(unsigned i=0;i<6;i++){
        unsigned id=i%3;
        assert(next_request()==&slots[(id+1)%3]);
        put(urgent,(id+1)%3);
        if(id==2) assert(next_request()==&slots[i==2?LIGHT:CLIMATE]);
    }
    for(unsigned i=0;i<3;i++) assert(next_request());
    assert(!next_request());
    /* 模拟上一笔已超时且仍在排队。新的请求不得改写在途缓冲。 */
    Request *r=&slots[TOUCH];
    r->pending=true;r->addr=0x38;r->op=REG_READ;r->len=5;
    put(urgent,TOUCH);osSemaphoreRelease(ready);
    assert(!board_touch_report(out) && !calls);
    service_once(0);
    assert(calls==1 && out[0]==0);
    assert(board_touch_report(out) && calls==2 && out[0]==2);
    tick=10;r->submitted=UINT32_MAX-19;
    assert(execute(r)==-1 && calls==2);
    ++r->submitted;
    assert(execute(r)==0 && calls==3);
    assert(!read_regs(NULL,0x57,7,out,sizeof out) && out[191]==4);
    assert(read_regs(NULL,0x57,7,out,193)==-1 && calls==4);
    assert(sht_read(NULL,out)==1 && out[0]==4);
    assert(write_regs(NULL,0x68,0,out,1)==-1);
    puts("I2C: 3:1 fairness, FIFO, queue full, late reply, tick wrap, 192 B, NACK and HAL failure OK");
}
