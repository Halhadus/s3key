/* SPDX-FileCopyrightText: 2015-2024 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Apache-2.0
 * Modified for S3Key: fixed authenticated A/B boot flow.
 */
#include <sys/reent.h>
#include "bootloader_init.h"
#include "bootloader_utility.h"
void bootloader_after_init(void);
void __attribute__((noreturn)) call_start_cpu0(void) {
    if(bootloader_init()!=ESP_OK) bootloader_reset();
    bootloader_after_init();
    bootloader_state_t state={0};
    if(!bootloader_utility_load_partition_table(&state)) bootloader_reset();
    int selected=bootloader_utility_get_selected_boot_partition(&state);
    if(selected==INVALID_INDEX) bootloader_reset();
    bootloader_utility_load_boot_image(&state,selected);
}
struct _reent *__getreent(void) { return _GLOBAL_REENT; }
