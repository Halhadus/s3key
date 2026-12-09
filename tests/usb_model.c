/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../firmware/usb_esp.c"
static unsigned mounted,bus_suspended,waited,delayed,resets,power_suspended;
int usb_configured,recovery_mode;
unsigned boot_status;
void model_usb_reset(void) { mounted=bus_suspended=waited=delayed=resets=power_suspended=usb_started=usb_configured=recovery_mode=boot_status=0; }
void model_usb_mount(void) { mounted=1;bus_suspended=0;tud_mount_cb(); }
void model_usb_suspend(void) { bus_suspended=1;tud_suspend_cb(false); }
void model_usb_resume(void) { bus_suspended=0;tud_resume_cb(); }
void model_usb_unmount(void) { mounted=0;tud_umount_cb(); }
unsigned model_usb_value(unsigned i) { unsigned values[]={usb_configured,power_suspended,resets,waited,delayed};return i<5?values[i]:0; }
bool tud_mounted(void) { return mounted; }
bool tud_suspended(void) { return bus_suspended; }
bool tud_hid_ready(void) { return mounted && !bus_suspended; }
bool tud_hid_report(uint8_t id,const void *data,uint16_t n) { (void)id;(void)data;return n==64 && tud_hid_ready(); }
bool tud_task_ext(uint32_t timeout,bool in_isr) { (void)in_isr;waited=timeout;return true; }
bool tusb_init(void) { return true; }
int usb_new_phy(const usb_phy_config_t *config,usb_phy_handle_t *out) { (void)config;*out=(void *)1;return ESP_OK; }
void vTaskDelay(unsigned ticks) { delayed+=ticks; }
void power_usb_suspend(int state) { power_suspended=!!state; }
void ccid_reset(void) { resets++; }
void hid_reset(void) { resets++; }
void hid_receive(const uint8_t packet[64]) { (void)packet; }
void board_led_wink(void) {}
