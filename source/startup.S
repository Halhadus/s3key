/* SPDX-License-Identifier: GPL-3.0-or-later */
.section .iram.entry,"ax"
.global _start
.type _start,@function
.align 4
_start:
    movi a0, 0
    wsr a0, intenable
    wsr a0, windowbase
    rsync
    movi a0, 1
    wsr a0, windowstart
    rsync
    movi a1, __stack_top
    movi a0, 0x40000000
    wsr a0, vecbase
    movi a0, 0x40020
    wsr a0, ps
    rsync
    movi a0, 0
    /* The root window has no caller frame for a CALL8 spill. */
    movi a4, s3_start
    callx4 a4
1:  j 1b
.size _start, .-_start
