/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "presence.h"
#include "touch.h"
#include "transport.h"
#include "runtime.h"
#include "power.h"
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms) {
    if(!touch_begin()) return 0;int active=power_is_active();power_active(0);uint32_t start=ticks(),stable=start;unsigned released=0,pressed_before=0,result=0;presence_status(1);
    while((uint32_t)(ticks()-start)<timeout_ms) {
        platform_poll();if(operation_cancelled() || !transport_mounted()) break;unsigned inputs=presence_inputs();uint32_t now=ticks();
        if(inputs&PRESENCE_EXCLUDED) break;
        if(inputs&PRESENCE_INVALID) { released=pressed_before=0;stable=now; }
        else { int pressed=!!(inputs&(PRESENCE_BUTTON|PRESENCE_TOUCH));
            if(!released) { if(pressed) stable=now;else if((uint32_t)(now-stable)>=25) { released=1;stable=now; } }
            else if(!pressed) { stable=now;pressed_before=0; }else { if(!pressed_before) { stable=now;pressed_before=1; }if((uint32_t)(now-stable)>=hold_ms) { result=1;break; } }
        }
        s3_wait(1);
    }touch_end();power_active(active);presence_status(0);return result;
}
int user_presence(unsigned timeout_ms) { return user_presence_hold(timeout_ms,25); }
