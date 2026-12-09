/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#define ESP_OK 0
typedef struct { int max_freq_mhz,min_freq_mhz;bool light_sleep_enable; } esp_pm_config_t;
int esp_pm_configure(const esp_pm_config_t *);
int esp_pm_get_configuration(void *);
