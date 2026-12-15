/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartcard.h"
#define STORE_BYTES VAULT_SIZE
#define STORE_ENTRIES 257u
#define STORE_RECORD_MAX 2048u
#define store_flash_read vault_flash_read
#define store_flash_write vault_flash_write
#define store_flash_erase vault_flash_erase
#define store_seal vault_secret_seal
#define store_unload vault_store_unload
#define store_init vault_store_init
#define store_inspect vault_store_inspect
#define store_open vault_store_open
#define store_probe vault_store_probe
#define store_ready vault_store_ready
#define store_available vault_store_available
#define store_get vault_store_get
#define store_put vault_store_put
#define store_patch vault_store_patch
#define store_delete vault_store_delete
#define store_clear vault_store_clear
#define store_update vault_store_update
#define store_size vault_store_size
_Static_assert(128u+224u+256u*2112u<VAULT_SIZE/2,"vault bank capacity");
#include "object_store.inc"
