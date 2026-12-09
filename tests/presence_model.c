/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "board.h"
static uint32_t now,start,events[32][2],count,cancel_at,unmount_at;
static unsigned inputs,waiting,polls,touch_running,quantum=1;
void model_presence_reset(uint32_t base) { now=start=base;count=inputs=waiting=polls=touch_running=0;quantum=1;cancel_at=unmount_at=UINT32_MAX; }
void model_presence_quantum(unsigned value) { quantum=value; }
void model_presence_event(unsigned at,unsigned state) { if(count<32) { events[count][0]=at;events[count++][1]=state; } }
void model_presence_cancel(unsigned at) { cancel_at=at; }
void model_presence_unmount(unsigned at) { unmount_at=at; }
unsigned model_presence_elapsed(void) { return now-start; }
unsigned model_presence_waiting(void) { return waiting; }
unsigned model_presence_polls(void) { return polls; }
uint32_t ticks(void) { return now; }
void vTaskDelay(unsigned ticks) { now+=ticks*quantum; }
void platform_poll(void) { polls++;for(unsigned i=0;i<count;i++) if(now-start>=events[i][0]) inputs=events[i][1]; }
int operation_cancelled(void) { return now-start>=cancel_at; }
int transport_mounted(void) { return now-start<unmount_at; }
void presence_status(int value) { waiting=!!value; }
int board_touch_begin(void) { touch_running=1;return 1; }
void board_touch_end(void) { touch_running=0; }
unsigned model_presence_touch_running(void) { return touch_running; }
unsigned board_presence_inputs(void) { return inputs; }
