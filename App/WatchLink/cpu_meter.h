#pragma once
#include <stdint.h>

/* One scheduled task at any instant. A switch is the boundary between
 * consecutive intervals. ISR time belongs to the interrupted task. */
enum { CPU_LVGL, CPU_LINK, CPU_IDLE, CPU_TIMER, CPU_COUNT };
enum { CPU_BASELINE, CPU_VALID, CPU_INVALID };
typedef struct {
    uint32_t us, task[CPU_COUNT];
    uint8_t state;
} CpuWindow;

typedef struct {
    const void *id[CPU_COUNT];
    uint32_t start, last, ticks, elapsed[CPU_COUNT];
    unsigned current;
    uint8_t unknown;
} CpuMeter;

static inline void cpu_account(CpuMeter *m, uint32_t now)
{
    /* Unsigned subtraction is valid across a counter wrap. */
    if (m->current < CPU_COUNT) m->elapsed[m->current] += now - m->last;
    else m->unknown = 1;
    m->last = now;
}

static inline void cpu_enter(CpuMeter *m, const void *task, uint32_t now)
{
    cpu_account(m, now);
    unsigned i = 0;
    while (i < CPU_COUNT && m->id[i] != task) ++i;
    m->current = i;
}

static inline void cpu_begin(CpuMeter *m, const void *task, uint32_t now, uint32_t tick)
{
    m->start = m->last = now;
    m->ticks = tick;
    m->current = CPU_COUNT;
    m->unknown = 0;
    for (unsigned i=0; i<CPU_COUNT; ++i) {
        m->elapsed[i] = 0;
        if (m->id[i] == task) m->current = i;
    }
}

static inline void cpu_finish(CpuMeter *m, uint32_t now, uint32_t tick, CpuWindow *out)
{
    cpu_account(m, now); /* include the running task up to the snapshot */
    out->us = now - m->start;
    uint32_t ms = tick - m->ticks;
    uint32_t sum = 0;
    for (unsigned i=0; i<CPU_COUNT; ++i) {
        out->task[i] = m->elapsed[i];
        sum += m->elapsed[i];
        m->elapsed[i] = 0;
    }
    /* Reject unknown tasks, a stalled clock, and long gaps. FreeRTOS runs
     * at 1 kHz. The two clocks are allowed 50 ms of scheduling jitter. */
    out->state = (!m->unknown && ms >= 900 && ms <= 4500 &&
                  out->us >= ms*1000u - 50000u && out->us <= ms*1000u + 50000u &&
                  sum == out->us) ? CPU_VALID : CPU_INVALID;
    m->start = now;
    m->ticks = tick;
    m->unknown = 0;
}
