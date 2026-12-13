/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include <limits.h>
#include <string.h>
typedef struct Block { size_t size;struct Block *previous,*next;uintptr_t check; } Block;
static Block *first;
static uintptr_t bottom,top;
#define ALIGNMENT 16u
#define BUSY ((size_t)1)
#define HEADER ((sizeof(Block)+ALIGNMENT-1)&~(ALIGNMENT-1))
static uintptr_t cookie(const Block *b) { return (uintptr_t)b^b->size^(uintptr_t)b->previous^(uintptr_t)b->next^(uintptr_t)0x28764468; }
static void seal(Block *b) { if(b) b->check=cookie(b); }
static int valid(const Block *b) { uintptr_t p=(uintptr_t)b;return p>=bottom && p<=top-HEADER && !(p&(ALIGNMENT-1)) && !(b->size&(ALIGNMENT-2)) && (b->size&~BUSY)<=top-p-HEADER && b->check==cookie(b); }
static int aligned(size_t size,size_t *out) { if(!size || size>SIZE_MAX-ALIGNMENT+1) return 0;*out=(size+ALIGNMENT-1)&~(ALIGNMENT-1);return 1; }
void s3_heap_init(void *memory,size_t size) {
    uintptr_t start=(uintptr_t)memory;if(start>UINTPTR_MAX-(ALIGNMENT-1) || size>UINTPTR_MAX-start) s3_panic();uintptr_t end=(start+size)&~(uintptr_t)(ALIGNMENT-1);start=(start+ALIGNMENT-1)&~(uintptr_t)(ALIGNMENT-1);if(end<start || end-start<HEADER+ALIGNMENT) s3_panic();bottom=start;top=end;first=(Block *)start;first->size=end-start-HEADER;first->previous=first->next=0;seal(first);
}
static void split(Block *b,size_t size) {
    size_t available=b->size&~BUSY;if(available-size<HEADER+ALIGNMENT) return;Block *tail=(Block *)((uint8_t *)b+HEADER+size);tail->size=available-size-HEADER;tail->previous=b;tail->next=b->next;if(tail->next) { tail->next->previous=tail;seal(tail->next); }b->next=tail;b->size=size|(b->size&BUSY);seal(tail);seal(b);
}
void *s3_alloc(size_t size) {
    if(!aligned(size,&size)) return 0;uint32_t state=s3_irq_save();for(Block *b=first;b;b=b->next) { if(!valid(b)) s3_panic();if(!(b->size&BUSY) && b->size>=size) { split(b,size);b->size|=BUSY;seal(b);s3_irq_restore(state);return (uint8_t *)b+HEADER; } }s3_irq_restore(state);return 0;
}
static void merge_next(Block *b) { if(b->size&BUSY) return;Block *next=b->next;if(next) { if(!valid(next) || next->previous!=b || (uint8_t *)b+HEADER+b->size!=(uint8_t *)next) s3_panic();if(next->size&BUSY) return;b->size+=HEADER+next->size;b->next=next->next;if(b->next) { b->next->previous=b;seal(b->next); }seal(b); } }
void s3_free(void *pointer) {
    if(!pointer) return;uint32_t state=s3_irq_save();uintptr_t p=(uintptr_t)pointer;if(p<bottom+HEADER || p>=top || (p&(ALIGNMENT-1))) s3_panic();Block *b=(Block *)(p-HEADER);if(!valid(b) || !(b->size&BUSY)) s3_panic();size_t length=b->size;s3_irq_restore(state);volatile uint8_t *bytes=pointer;size_t n=length&~BUSY;while(n--) *bytes++=0;state=s3_irq_save();if(!valid(b) || b->size!=length) s3_panic();b->size&=~BUSY;seal(b);merge_next(b);if(b->previous) { if(!valid(b->previous) || b->previous->next!=b) s3_panic();if(!(b->previous->size&BUSY)) merge_next(b->previous); }s3_irq_restore(state);
}
void *s3_calloc(size_t count,size_t size) { if(size && count>SIZE_MAX/size) return 0;size_t n=count*size;void *p=s3_alloc(n);if(p) memset(p,0,n);return p; }
void *s3_realloc(void *pointer,size_t size) {
    if(!pointer) return s3_alloc(size);if(!size) { s3_free(pointer);return 0; }size_t wanted;if(!aligned(size,&wanted)) return 0;uint32_t state=s3_irq_save();uintptr_t p=(uintptr_t)pointer;if(p<bottom+HEADER || p>=top || (p&(ALIGNMENT-1))) s3_panic();Block *b=(Block *)(p-HEADER);if(!valid(b) || !(b->size&BUSY)) s3_panic();size_t old=b->size&~BUSY;if(wanted<=old) { s3_irq_restore(state);volatile uint8_t *clear=(uint8_t *)pointer+size;for(size_t i=size;i<old;i++) *clear++=0;state=s3_irq_save();if(!valid(b) || b->size!=(old|BUSY)) s3_panic();split(b,wanted);if(b->next) merge_next(b->next);s3_irq_restore(state);return pointer; }s3_irq_restore(state);void *next=s3_alloc(size);if(!next) return 0;memcpy(next,pointer,old);s3_free(pointer);return next;
}
size_t s3_heap_available(void) { uint32_t state=s3_irq_save();size_t n=0;for(Block *b=first;b;b=b->next) { if(!valid(b)) s3_panic();if(!(b->size&BUSY)) n+=b->size; }s3_irq_restore(state);return n; }
