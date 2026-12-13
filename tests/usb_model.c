/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/usb_app.c"
static unsigned mounted,bus_suspended,waited,delayed,resets,power_suspended,watchdog_feeds,work_active,wait_active,queued;
int usb_configured,recovery_mode;
unsigned boot_status;
void model_usb_reset(void) { mounted=bus_suspended=waited=delayed=resets=power_suspended=work_active=wait_active=queued=watchdog_feeds=usb_started=usb_configured=recovery_mode=boot_status=0; }
void model_usb_mount(void) { mounted=1;bus_suspended=0;tud_mount_cb(); }
void model_usb_suspend(void) { bus_suspended=1;tud_suspend_cb(false); }
void model_usb_resume(void) { bus_suspended=0;tud_resume_cb(); }
void model_usb_unmount(void) { mounted=0;tud_umount_cb(); }
unsigned model_usb_value(unsigned i) { unsigned values[]={usb_configured,power_suspended,resets,waited,delayed,watchdog_feeds,work_active,wait_active};return i<8?values[i]:0; }
bool tud_mounted(void) { return mounted; }
bool tud_suspended(void) { return bus_suspended; }
bool tud_hid_ready(void) { return mounted && !bus_suspended; }
bool tud_hid_report(uint8_t id,const void *data,uint16_t n) { (void)id;(void)data;return n==64 && tud_hid_ready(); }
bool tud_task_ext(uint32_t timeout,bool in_isr) { (void)in_isr;waited=timeout;return true; }
bool tusb_init(void) { return true; }
int s3_usb_phy_init(void) { return 1; }
bool tud_task_event_ready(void) { return queued; }
void model_usb_pending(unsigned value) { queued=value; }
void s3_wait(uint32_t milliseconds) { delayed=milliseconds;wait_active=work_active; }
void power_active(int active) { work_active=!!active; }
int power_is_active(void) { return work_active; }
void power_usb_suspend(int state) { power_suspended=!!state; }
void ccid_reset(void) { resets++; }
void hid_reset(void) { resets++; }
void hid_receive(const uint8_t packet[64]) { (void)packet; }
void led_wink(void) {}

void s3_watchdog_feed(void) { watchdog_feeds++; }
