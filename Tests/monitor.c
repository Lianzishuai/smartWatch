#include "watch_link.h"
#include <string.h>
void guard_report(uint8_t *p)
{
    const uint8_t simulated[20]={1,1,2,0,'t','a','s','k','H','e','a','l','t','h'};
    memcpy(p,simulated,sizeof simulated);
}
extern int ticks;
void board_memory(LinkMemory *s) {
    s->valid=0x3d;
    s->heap_size=65536; s->heap_free=44672; s->heap_low=42144;
    const uint32_t sizes[]={16384,2048,512,512}, low[]={8352,744,308,192};
    for(int i=0;i<4;i++){s->stack[i].size=sizes[i];s->stack[i].low=low[i];}
}
/* Model a known timeline for the WPF preview; never compiled for ARM. */
static CpuMeter sim;
static int cpu_active;
static unsigned sequence;
static const uint8_t task_ids[4] = {0,1,2,3};
void board_cpu_stop(void){cpu_active=0; sequence=0;}
void board_cpu_sample(CpuWindow *out,uint32_t tick)
{
    uint32_t now=tick*1000u + 0xfff00000u; /* cross wrap */
    if(!cpu_active){
        for(int i=0;i<4;i++) sim.id[i]=&task_ids[i];
        cpu_begin(&sim,&task_ids[CPU_LINK],now,tick);
        cpu_active=1;
        *out=(CpuWindow){0};
        return;
    }
    const uint8_t pattern[]={18,16,19,17,22,25,20,19,24,46,62,37,32,19,17,
        21,18,16,22,19,28,42,79,57,65,43,28,21,18,24,20,21,31,37,52,41,
        26,20,17,18,21,26,34,38};
    uint32_t duration=now-sim.start;
    uint32_t busy=pattern[sequence++%sizeof pattern];
    uint32_t link=duration/1000u*(30u+busy), timer=duration/1000u*3u;
    uint32_t idle=duration/100u*(100u-busy);
    cpu_enter(&sim,&task_ids[CPU_LVGL],sim.start+link);
    cpu_enter(&sim,&task_ids[CPU_TIMER],now-idle-timer);
    cpu_enter(&sim,&task_ids[CPU_IDLE],now-idle);
    cpu_enter(&sim,&task_ids[CPU_LINK],now);
    cpu_finish(&sim,now,tick,out);
}
#include "monitor_mock.h"
uint16_t board_task_frame(uint8_t *out,uint16_t cap,const uint32_t *lv) {
    if (!live) seed(10);
    schedule((unsigned)ticks);
    return wlmon_frame(out,cap,lv);
}
void board_tasks_stop(void){wlmon_stop();}
