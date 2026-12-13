#pragma once
#include <stdbool.h>
typedef unsigned esp_efuse_block_t;
typedef unsigned esp_efuse_purpose_t;
enum { EFUSE_BLK_KEY0,ESP_EFUSE_KEY_PURPOSE_HMAC_UP=8,ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_DIGITAL_SIGNATURE=7,ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_1=2,ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_2=3 };
esp_efuse_purpose_t esp_efuse_get_key_purpose(esp_efuse_block_t);
bool esp_efuse_get_key_dis_read(esp_efuse_block_t);
bool esp_efuse_get_key_dis_write(esp_efuse_block_t);
bool esp_efuse_get_keypurpose_dis_write(esp_efuse_block_t);

typedef struct { unsigned id; } esp_efuse_desc_t;
#define ESP_OK 0
int esp_efuse_write_field_bit(const esp_efuse_desc_t *field[]);
