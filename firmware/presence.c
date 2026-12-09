/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "board.h"
#include "transport.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms) {
    uint32_t start=ticks(),stable=start;unsigned released=0;presence_status(1);
    while((uint32_t)(ticks()-start)<timeout_ms) {
        platform_poll();if(operation_cancelled() || !transport_mounted()) break;unsigned inputs=board_presence_inputs();uint32_t now=ticks();
        if(inputs&BOARD_PRESENCE_EXCLUDED) break;
        if(inputs&BOARD_PRESENCE_INVALID) { released=0;stable=now; }
        else { int pressed=!!(inputs&(BOARD_PRESENCE_BUTTON|BOARD_PRESENCE_TOUCH));
            if(!released) { if(pressed) stable=now;else if((uint32_t)(now-stable)>=25) { released=1;stable=now; } }
            else if(!pressed) stable=now;else if((uint32_t)(now-stable)>=hold_ms) { presence_status(0);return 1; }
        }
        vTaskDelay(1);
    }presence_status(0);return 0;
}
int user_presence(unsigned timeout_ms) { return user_presence_hold(timeout_ms,25); }
