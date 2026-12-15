/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartcard.h"
#define STORE_BYTES OBJECT_SIZE
#define STORE_ENTRIES CARD_OBJECT_COUNT
#define STORE_RECORD_MAX CARD_OBJECT_MAX
#define store_flash_read object_flash_read
#define store_flash_write object_flash_write
#define store_flash_erase object_flash_erase
#define store_seal application_secret_seal
#define store_unload objects_unload
#define store_init objects_init
#define store_inspect objects_inspect
#define store_probe objects_probe
#define store_ready objects_ready
#define store_available object_available
#define store_get object_get
#define store_put object_put
#define store_patch object_patch
#define store_delete object_delete
#define store_clear object_clear
#define store_update object_update
#define store_size object_size
#include "object_store.inc"
