/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "presence.h"
static uint32_t now,start,events[32][2],count,cancel_at,unmount_at;
static unsigned inputs,waiting,polls,touch_running,quantum=1,active,active_polls;
void model_presence_reset(uint32_t base) { now=start=base;count=inputs=waiting=polls=touch_running=0;quantum=active=1;active_polls=0;cancel_at=unmount_at=UINT32_MAX; }
void model_presence_quantum(unsigned value) { quantum=value; }
void model_presence_event(unsigned at,unsigned state) { if(count<32) { events[count][0]=at;events[count++][1]=state; } }
void model_presence_cancel(unsigned at) { cancel_at=at; }
void model_presence_unmount(unsigned at) { unmount_at=at; }
unsigned model_presence_elapsed(void) { return now-start; }
unsigned model_presence_waiting(void) { return waiting; }
unsigned model_presence_polls(void) { return polls; }
uint32_t ticks(void) { return now; }
void s3_wait(unsigned ticks) { now+=ticks*quantum; }
void platform_poll(void) { polls++;if(active) active_polls++;for(unsigned i=0;i<count;i++) if(now-start>=events[i][0]) inputs=events[i][1]; }
int operation_cancelled(void) { return now-start>=cancel_at; }
int transport_mounted(void) { return now-start<unmount_at; }
void presence_status(int value) { waiting=!!value; }
int touch_begin(void) { touch_running=1;return 1; }
void touch_end(void) { touch_running=0; }
unsigned model_presence_touch_running(void) { return touch_running; }
unsigned presence_inputs(void) { return inputs; }
int power_is_active(void) { return active; }
void power_active(int value) { active=!!value; }
unsigned model_presence_active_polls(void) { return active_polls; }
