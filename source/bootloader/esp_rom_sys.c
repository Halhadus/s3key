/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2010-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "soc/soc_caps.h"
#include "esp_rom_caps.h"
#include "esp_rom_uart.h"
#include "rom/ets_sys.h"
#include "esp_rom_sys.h"
#include "target_config.h"

void esp_rom_output_putc(char c)
{
    if (c == '\n') {
        esp_rom_output_tx_one_char('\r');
        esp_rom_output_tx_one_char('\n');
    } else if (c == '\r') {
    } else {
      esp_rom_output_tx_one_char(c);
    }
}

static void esp_rom_output_noop(char c)
{
    (void)c;
}

void (* _putc1)(char c) = esp_rom_output_putc;
/* Initialize _putc2 to a noop function (not NULL) so it is safe to call even before
 * bootloader BSS is cleared, e.g. from bootloader hooks (bootloader_before_init).
 * In log_v2, ESP_LOG routes output through esp_rom_output_to_channels() which calls
 * _putc2 directly. If _putc2 were NULL or uninitialised at that point, it would crash.
 * Channel 2 output is disabled later (set to NULL) once startup determines it is unused. */
void (* _putc2)(char c) = esp_rom_output_noop;

void esp_rom_output_to_channels(char c)
{
    if (_putc1) {
        _putc1(c);
    }

    if (_putc2) {
        _putc2(c);
    }
}

void esp_rom_install_channel_putc(int channel, void (*putc)(char c))
{
    switch (channel) {
    case 1:
        _putc1 = putc;
        ets_install_putc1(putc);
        break;
    case 2:
        _putc2 = putc;
        ets_install_putc2(putc);
        break;
    default:
        break;
    }
}
