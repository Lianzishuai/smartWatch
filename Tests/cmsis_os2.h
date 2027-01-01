#pragma once
#include "main.h"
#include <assert.h>
#define osKernelGetTickCount() xTaskGetTickCount()
#include <stdlib.h>
#include <string.h>
enum {osMutexPrioInherit,osTimerOnce,osOK,osWaitForever};
typedef struct {const char *name; int attr_bits;} osMutexAttr_t;
typedef int *osMutexId_t;
typedef struct {unsigned n, size, used; char bytes[128];} *osMessageQueueId_t;
typedef struct {unsigned max,count;} *osSemaphoreId_t;
static inline osSemaphoreId_t osSemaphoreNew(unsigned max,unsigned initial,void *attr) {
    osSemaphoreId_t s=calloc(1,sizeof *s);s->max=max;s->count=initial;return s;
}
static inline int osSemaphoreAcquire(osSemaphoreId_t s,unsigned timeout) {
    if(!s->count) return -1;
    --s->count;return osOK;
}
static inline int osSemaphoreRelease(osSemaphoreId_t s) {
    if(s->count==s->max) return -1;
    ++s->count;return osOK;
}
typedef void (*osTimerId_t)(void *);
static inline osMutexId_t osMutexNew(const osMutexAttr_t *attrs) {return calloc(1,sizeof(int));}
static inline int osMutexAcquire(osMutexId_t lock,int t) {assert(!*lock);*lock=1;return osOK;}
static inline void osMutexRelease(osMutexId_t lock) {assert(*lock);*lock=0;}
static inline osMessageQueueId_t osMessageQueueNew(unsigned n,unsigned size,void *attr) {
    osMessageQueueId_t q=calloc(1,sizeof *q);assert(n*size<=sizeof q->bytes);
    q->n=n;q->size=size;return q;
}
static inline int osMessageQueuePut(osMessageQueueId_t q,const void *p,int a,int b) {
    if(q->used==q->n) return -1;
    memcpy(q->bytes+q->size*q->used++,p,q->size);return osOK;
}
static inline int osMessageQueueGet(osMessageQueueId_t q,void *p,void *a,int b) {
    if(!q->used) return -1;
    memcpy(p,q->bytes,q->size);memmove(q->bytes,q->bytes+q->size,q->size*--q->used);return osOK;
}
static inline osTimerId_t osTimerNew(osTimerId_t f,int type,void *user,void *attr) {return f;}
int osTimerStart(osTimerId_t f,unsigned delay);
