/* Compile the actual supervision logic with fake hardware registers. */
#define GUARD_TEST
#include "../../App/BSP/watch_guard.c"

static void reboot(unsigned by_watchdog, unsigned reason, unsigned missing, const char *name)
{
    memset((void *)done,0,sizeof done);
    active=last_fault=last_missing=0;
    memset(last_name,0,sizeof last_name);
    reset_flag=by_watchdog;
    guard_start();
    uint8_t info[20];
    guard_report(info);
    assert(info[0]==1 && info[1]==1 && info[2]==reason && info[3]==missing);
    assert(!strcmp((char*)(info+4),name));
    assert(registers[0]==123 && registers[1]==456 && registers[2]==789);
}
int main(void)
{
    reboot(0,0,0,"");
    for(unsigned skip=0;skip<GUARD_COUNT;skip++) {
        unsigned before=feeds;
        for(unsigned i=0;i<GUARD_COUNT;i++) if(i!=skip) guard_progress(i);
        guard_check();
        assert(feeds==before);
        guard_progress(skip);
        guard_check();
        assert(feeds==before+1 && !registers[8]);
    }
    for(unsigned i=0;i<GUARD_COUNT;i++) if(i!=GUARD_CLOCK) guard_progress(i);
    guard_check();
    reboot(1,FAULT_IWDG,1<<GUARD_CLOCK,"");
    for(unsigned i=0;i<GUARD_COUNT;i++) if(i!=GUARD_I2C) guard_progress(i);
    guard_check();
    reboot(1,FAULT_IWDG,0,"taskI2C");
    guard_failure(FAULT_STACK,"taskEnvironment");
    reboot(1,FAULT_STACK,0,"taskEnvironment");
    reboot(0,FAULT_STACK,0,"taskEnvironment");
    guard_failure(FAULT_HEAP,"startup");
    reboot(1,FAULT_HEAP,0,"startup");
    guard_failure(FAULT_LVGL,"taskLVGL");
    reboot(1,FAULT_LVGL,0,"taskLVGL");
    reboot(1,FAULT_IWDG,0,"");
    assert(motor_off==3);
    puts("Guard: feed gating, seven stalled tasks, backup isolation, fault persistence and motor cutoff OK");
}
