/* SPDX-License-Identifier: GPL-3.0-or-later */
ENTRY(_start)
MEMORY {
    iram (rx) : ORIGIN = 0x40378000, LENGTH = 0x8000
    dram (rw) : ORIGIN = 0x3fc90000, LENGTH = 0x41e00
    drom (r) : ORIGIN = 0x3c100020, LENGTH = 0xfffe0
    irom (rx) : ORIGIN = 0x42000020, LENGTH = 0xfffe0
}
SECTIONS {
    .flash.rodata : { KEEP(*(.app_description)) *(.rodata .rodata.* .srodata .srodata.*) *(.eh_frame*) } > drom
    .iram.text : { KEEP(*(.iram.entry)) *(.iram.literal .iram.literal.* .iram.text .iram.text.* .iram0.literal .iram0.text .iram1 .iram1.*) } > iram
    __iram_end = ORIGIN(iram) + LENGTH(iram);
    .dram.data : { *(.data .data.* .sdata .sdata.* .dram.data .dram.data.* .dram1 .dram1.*) } > dram
    .dram.bss (NOLOAD) : { . = ALIGN(16); __bss_start = .; *(.bss .bss.* .sbss .sbss.* COMMON); . = ALIGN(16); __bss_end = .; } > dram
    .flash.text : { *(.literal .literal.* .text .text.* .stub .gnu.warning .gnu.linkonce.t.*) } > irom
    __heap_start = ALIGN(__bss_end,16);
    __stack_top = 0x3fcd7e00;
    __stack_bottom = __stack_top - 24576;
    __stack_guard_start = __stack_bottom - 256;
    __heap_end = __stack_guard_start;
    /DISCARD/ : { *(.note.GNU-stack .comment) }
}
ASSERT(__heap_end - __heap_start >= 32768, "Internal heap is too small")
ASSERT(SIZEOF(.iram.text) <= LENGTH(iram), "IRAM overflow")
ASSERT(s3_start >= ADDR(.iram.text) && s3_start < ADDR(.iram.text) + SIZEOF(.iram.text), "C startup must be in IRAM")
ASSERT(s3_cache_init >= ADDR(.iram.text) && s3_cache_init < ADDR(.iram.text) + SIZEOF(.iram.text), "Cache initialization must be in IRAM")
