/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "usb_ids.h"
#include "transport.h"
#include "ccid.h"
#include "board.h"
#include "power.h"
#include "tusb.h"
#include "esp_private/usb_phy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
static usb_phy_handle_t phy;
static unsigned usb_started;
static const tusb_desc_device_t device={.bLength=18,.bDescriptorType=TUSB_DESC_DEVICE,.bcdUSB=0x0200,.bMaxPacketSize0=64,.idVendor=S3KEY_USB_VID,.idProduct=S3KEY_USB_PID,.bcdDevice=0x0103,.iManufacturer=1,.iProduct=2,.bNumConfigurations=1};
static const uint8_t report[]={0x06,0xd0,0xf1,0x09,1,0xa1,1,0x09,0x20,0x15,0,0x26,0xff,0,0x75,8,0x95,64,0x81,2,0x09,0x21,0x75,8,0x95,64,0x91,2,0xc0};
static const uint8_t config[]={TUD_CONFIG_DESCRIPTOR(1,2,0,TUD_CONFIG_DESC_LEN+TUD_HID_INOUT_DESC_LEN+77,0,100),TUD_HID_INOUT_DESCRIPTOR(0,0,HID_ITF_PROTOCOL_NONE,sizeof(report),0x01,0x81,64,5),0x9,0x4,0x1,0x0,0x2,0xb,0x0,0x0,0x0,0x36,0x21,0x10,0x1,0x0,0x7,0x2,0x0,0x0,0x0,0xa0,0xf,0x0,0x0,0xa0,0xf,0x0,0x0,0x1,0x80,0x25,0x0,0x0,0x80,0x25,0x0,0x0,0x1,0xfe,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0xfe,0x0,0x4,0x0,0x2a,0x20,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x1,0x7,0x5,0x2,0x2,0x40,0x0,0x0,0x7,0x5,0x82,0x2,0x40,0x0,0x0};
uint8_t const *tud_descriptor_device_cb(void) { return (const uint8_t *)&device; }
uint8_t const *tud_descriptor_configuration_cb(uint8_t index) { (void)index;return config; }
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) { (void)instance;return report; }
uint16_t const *tud_descriptor_string_cb(uint8_t index,uint16_t language) { (void)language;static uint16_t buffer[32];const char *s=index==1 || index==2?"S3Key":0;if(!index) { buffer[0]=0x0304;buffer[1]=0x0409;return buffer; }if(!s) return 0;unsigned n=strlen(s);if(n>31) n=31;for(unsigned i=0;i<n;i++) buffer[i+1]=(uint8_t)s[i];buffer[0]=(TUSB_DESC_STRING<<8)|(2*n+2);return buffer; }
uint16_t tud_hid_get_report_cb(uint8_t instance,uint8_t id,hid_report_type_t type,uint8_t *buffer,uint16_t requested) { (void)instance;(void)id;(void)type;(void)buffer;(void)requested;return 0; }
void tud_hid_set_report_cb(uint8_t instance,uint8_t id,hid_report_type_t type,uint8_t const *buffer,uint16_t size) { (void)instance;(void)id;if(type==HID_REPORT_TYPE_OUTPUT && size==64) hid_receive(buffer); }
void tud_mount_cb(void) { usb_configured=1;power_usb_suspend(0); }
void tud_umount_cb(void) { usb_configured=0;power_usb_suspend(1);ccid_reset();hid_reset(); }
void tud_suspend_cb(bool remote_wakeup) { (void)remote_wakeup;usb_configured=0;power_usb_suspend(1);ccid_reset();hid_reset(); }
void tud_resume_cb(void) { usb_configured=tud_mounted();power_usb_suspend(!usb_configured); }
int transport_mounted(void) { return tud_mounted() && !tud_suspended(); }
int hid_send(const uint8_t packet[64]) { return tud_hid_ready() && tud_hid_report(0,packet,64); }
void transport_service(void) { if(usb_started) tud_task_ext(0,false); }
void transport_wait(unsigned timeout_ms) { if(!timeout_ms) return;unsigned quantum=portTICK_PERIOD_MS;timeout_ms=((timeout_ms+quantum-1)/quantum)*quantum;if(usb_started) tud_task_ext(timeout_ms,false);else vTaskDelay(pdMS_TO_TICKS(timeout_ms)); }
void usb_init_key(void) { usb_phy_config_t cfg={.controller=USB_PHY_CTRL_OTG,.target=USB_PHY_TARGET_INT,.otg_mode=USB_OTG_MODE_DEVICE,.otg_speed=USB_PHY_SPEED_FULL};if(usb_new_phy(&cfg,&phy)!=ESP_OK || !tusb_init()) { recovery_mode=1;boot_status=4; }else usb_started=1; }

void board_wink(void) { board_led_wink(); }
