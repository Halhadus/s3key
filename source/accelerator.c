/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "transport.h"
void s3_accelerator_progress(void) {
    static uint64_t serviced;static unsigned servicing;uint64_t now=s3_time_us();if(servicing || (now>=serviced && now-serviced<1000)) return;servicing=1;s3_watchdog_feed();transport_progress();serviced=s3_time_us();servicing=0;
}
int s3_accelerator_wait(uintptr_t address,uint32_t mask,uint32_t expected,uint32_t timeout_us) {
    uint64_t started=s3_time_us(),serviced=started;do { if((s3_read(address)&mask)==expected) return 1;uint64_t now=s3_time_us();if(now-started>=timeout_us) return 0;if(now-serviced>=1000) { s3_accelerator_progress();s3_wait(1);serviced=s3_time_us(); } }while(1);
}
