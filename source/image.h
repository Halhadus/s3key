/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef struct { uint32_t address,size; } ImageSlot;
typedef struct { uint32_t magic,security,reserved[2];char version[32],project[32];uint8_t remaining[176]; } ImageDescription;
enum { IMAGE_NEW,IMAGE_PENDING,IMAGE_VALID,IMAGE_INVALID,IMAGE_ABORTED,IMAGE_UNDEFINED=~0u };
const ImageSlot *image_running(void);
const ImageSlot *image_next(void);
int image_state(const ImageSlot *slot,unsigned *state);
int image_begin(const ImageSlot *slot,size_t length,unsigned *handle);
int image_abort(unsigned handle);
int image_write(unsigned handle,const void *data,size_t length);
int image_finish(unsigned handle);
int image_description(const ImageSlot *slot,ImageDescription *description);
int image_select(const ImageSlot *slot);
int image_confirm(void);
int image_rollback(void);
int image_verify(const ImageSlot *slot,size_t length);
int image_matches(const ImageSlot *slot,size_t length,const uint8_t expected[32]);
