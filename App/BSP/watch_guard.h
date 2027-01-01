#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { GUARD_UI, GUARD_MOTION, GUARD_HEALTH, GUARD_ENV, GUARD_CLOCK, GUARD_LINK, GUARD_I2C, GUARD_COUNT };
enum { FAULT_IWDG=1, FAULT_STACK, FAULT_HEAP, FAULT_LVGL, FAULT_ASSERT, FAULT_HARD };
void guard_start(void);
void guard_progress(unsigned id);
void guard_check(void);
void guard_failure(unsigned reason, const char *name);
void guard_report(uint8_t *out);
#ifdef __cplusplus
}
#endif
