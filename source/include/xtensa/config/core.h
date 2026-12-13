/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * xtensa/config/core.h -- HAL definitions dependent on CORE configuration
 *
 *  This header file is sometimes referred to as the "compile-time HAL" or CHAL.
 *  It pulls definitions tailored for a specific Xtensa processor configuration.
 *
 *  Sources for binaries meant to be configuration-independent generally avoid
 *  including this file (they may use the configuration-specific HAL library).
 *  It is normal for the HAL library source itself to include this file.
 */

/*
 * Copyright (c) 2005-2015 Cadence Design Systems, Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef XTENSA_CONFIG_CORE_H
#define XTENSA_CONFIG_CORE_H

/*  CONFIGURATION INDEPENDENT DEFINITIONS:  */
#ifdef __XTENSA__
#include <xtensa/hal.h>
#include <xtensa/xtensa-versions.h>
#else
#include "../hal.h"
#include "../xtensa-versions.h"
#endif

/*  CONFIGURATION SPECIFIC DEFINITIONS:  */
#ifdef __XTENSA__
#include <xtensa/config/core-isa.h>
#include <xtensa/config/core-matmap.h>
#include <xtensa/config/tie.h>
#else
#include "core-isa.h"
#include "core-matmap.h"
#include "tie.h"
#endif

#if defined (_ASMLANGUAGE) || defined (__ASSEMBLER__)
#ifdef __XTENSA__
#include <xtensa/config/tie-asm.h>
#else
#include "tie-asm.h"
#endif
#endif /*_ASMLANGUAGE or __ASSEMBLER__*/

/*----------------------------------------------------------------------
                GENERAL
  ----------------------------------------------------------------------*/

/*
 *  Separators for macros that expand into arrays.
 *  These can be predefined by files that #include this one,
 *  when different separators are required.
 */
/*  Element separator for macros that expand into 1-dimensional arrays:  */
#ifndef XCHAL_SEP
#define XCHAL_SEP           ,
#endif
/*  Array separator for macros that expand into 2-dimensional arrays:  */
#ifndef XCHAL_SEP2
#define XCHAL_SEP2          },{
#endif

/*----------------------------------------------------------------------
                                ERRATA
  ----------------------------------------------------------------------*/

/*
 *  Erratum T1020.H13, T1030.H7, T1040.H10, T1050.H4 (fixed in T1040.3 and T1050.1;
 *  relevant only in XEA1, kernel-vector mode, level-one interrupts and overflows enabled):
 */
/*
 *  Erratum 453 present in RE-2013.2 up to RF-2014.0, fixed in RF-2014.1.
 *  Applies to specific set of configuration options.
 *  Part of the workaround is to add ISYNC at certain points in the code.
 *  The workaround gated by this macro can be disabled if not needed, e.g. if
 *  zero-overhead loop buffer will be disabled, by defining _NO_ERRATUM_453.
 */
#if (   XCHAL_HW_MAX_VERSION >= XTENSA_HWVERSION_RE_2013_2 && \
        XCHAL_HW_MIN_VERSION <= XTENSA_HWVERSION_RF_2014_0 && \
        XCHAL_ICACHE_SIZE != 0    && XCHAL_HAVE_PIF /*covers also AXI/AHB*/ && \
        XCHAL_HAVE_LOOPS          && XCHAL_LOOP_BUFFER_SIZE != 0 && \
        XCHAL_CLOCK_GATING_GLOBAL && !defined(_NO_ERRATUM_453) )
#define XCHAL_ERRATUM_453       1
#else
#define XCHAL_ERRATUM_453       0
#endif

/*
 *  Erratum 497 present in RE-2012.2 up to RG/RF-2015.2
 *  Applies to specific set of configuration options.
 *  Workaround is to add MEMWs after at most 8 cache WB instructions
 */
#if ( ((XCHAL_HW_MAX_VERSION >= XTENSA_HWVERSION_RE_2012_0 &&    \
        XCHAL_HW_MIN_VERSION <= XTENSA_HWVERSION_RF_2015_2) ||   \
       (XCHAL_HW_MAX_VERSION >= XTENSA_HWVERSION_RG_2015_0 &&    \
        XCHAL_HW_MIN_VERSION <= XTENSA_HWVERSION_RG_2015_2)     \
      ) && \
      XCHAL_DCACHE_IS_WRITEBACK && \
      XCHAL_HAVE_AXI && \
      XCHAL_HAVE_PIF_WR_RESP && \
      XCHAL_HAVE_PIF_REQ_ATTR &&  !defined(_NO_ERRATUM_497) \
    )
#else
#endif

/*
 * Erratum 572 (releases TBD, but present in ESP32S3)
 * Disable zero-overhead loop buffer to prevent rare illegal instruction
 * exceptions while executing zero-overhead loops.
 */
#if ( XCHAL_HAVE_LOOPS && XCHAL_LOOP_BUFFER_SIZE != 0 )
#define XCHAL_ERRATUM_572   1
#else
#define XCHAL_ERRATUM_572   0
#endif

/*----------------------------------------------------------------------
                ISA
  ----------------------------------------------------------------------*/

#if XCHAL_HAVE_BE
#else
#endif

/*----------------------------------------------------------------------
                INTERRUPTS
  ----------------------------------------------------------------------*/

/*  Indexing macros:  */
/*  Note:  1 <= LOWPRI_LEVELS <= EXCM_LEVEL < DEBUGLEVEL <= NUM_INTLEVELS < NMILEVEL <= 15  */

/*  These values are constant for existing Xtensa processor implementations:  */

/*  Array of masks of interrupts at each interrupt level:  */

/*  These values are constant for existing Xtensa processor implementations:  */

/*  Mask of all low-priority interrupts:  */

/*  Mask of all interrupts masked by PS.EXCM (or CEXCM):  */

/*  Array of masks of interrupts at each range 1..n of interrupt levels:  */

/*  Array of levels of each possible interrupt:  */

/*  Array of types of each possible interrupt:  */

/*  Array of masks of interrupts for each type of interrupt:  */

/*  Interrupts that can be cleared using the INTCLEAR special register:  */
/*  Interrupts that can be triggered using the INTSET special register:  */

/*  Array of interrupts assigned to each timer (CCOMPARE0 to CCOMPARE3):  */

/*  For backward compatibility and for the array macros, define macros for
 *  each unconfigured interrupt number (unfortunately, the value of
 *  XTHAL_INTTYPE_UNCONFIGURED is not zero):  */
#if XCHAL_NUM_INTERRUPTS == 0
#endif
#if XCHAL_NUM_INTERRUPTS <= 1
#endif
#if XCHAL_NUM_INTERRUPTS <= 2
#endif
#if XCHAL_NUM_INTERRUPTS <= 3
#endif
#if XCHAL_NUM_INTERRUPTS <= 4
#endif
#if XCHAL_NUM_INTERRUPTS <= 5
#endif
#if XCHAL_NUM_INTERRUPTS <= 6
#endif
#if XCHAL_NUM_INTERRUPTS <= 7
#endif
#if XCHAL_NUM_INTERRUPTS <= 8
#endif
#if XCHAL_NUM_INTERRUPTS <= 9
#endif
#if XCHAL_NUM_INTERRUPTS <= 10
#endif
#if XCHAL_NUM_INTERRUPTS <= 11
#endif
#if XCHAL_NUM_INTERRUPTS <= 12
#endif
#if XCHAL_NUM_INTERRUPTS <= 13
#endif
#if XCHAL_NUM_INTERRUPTS <= 14
#endif
#if XCHAL_NUM_INTERRUPTS <= 15
#endif
#if XCHAL_NUM_INTERRUPTS <= 16
#endif
#if XCHAL_NUM_INTERRUPTS <= 17
#endif
#if XCHAL_NUM_INTERRUPTS <= 18
#endif
#if XCHAL_NUM_INTERRUPTS <= 19
#endif
#if XCHAL_NUM_INTERRUPTS <= 20
#endif
#if XCHAL_NUM_INTERRUPTS <= 21
#endif
#if XCHAL_NUM_INTERRUPTS <= 22
#endif
#if XCHAL_NUM_INTERRUPTS <= 23
#endif
#if XCHAL_NUM_INTERRUPTS <= 24
#endif
#if XCHAL_NUM_INTERRUPTS <= 25
#endif
#if XCHAL_NUM_INTERRUPTS <= 26
#endif
#if XCHAL_NUM_INTERRUPTS <= 27
#endif
#if XCHAL_NUM_INTERRUPTS <= 28
#endif
#if XCHAL_NUM_INTERRUPTS <= 29
#endif
#if XCHAL_NUM_INTERRUPTS <= 30
#endif
#if XCHAL_NUM_INTERRUPTS <= 31
#endif

/*
 *  Masks and levels corresponding to each *external* interrupt.
 */

/*----------------------------------------------------------------------
            EXCEPTIONS and VECTORS
  ----------------------------------------------------------------------*/

/*  For backward compatibility ONLY -- DO NOT USE (will be removed in future release):  */
#ifdef XCHAL_USER_VECTOR_VADDR
#endif
#ifdef XCHAL_USER_VECTOR_PADDR
#endif
#ifdef XCHAL_KERNEL_VECTOR_VADDR
#endif
#ifdef XCHAL_KERNEL_VECTOR_PADDR
#endif

/*  Indexing macros:  */

/*
 *  General Exception Causes
 *  (values of EXCCAUSE special register set by general exceptions,
 *   which vector to the user, kernel, or double-exception vectors).
 *
 *  DEPRECATED.  Please use the equivalent EXCCAUSE_xxx macros
 *  defined in <xtensa/corebits.h>.  (Note that these have slightly
 *  different names, they don't just have the XCHAL_ prefix removed.)
 */
/*10..15 reserved*/
/*21..23 reserved*/
/*30..31 reserved*/
/*40..63 reserved*/

/*
 *  Miscellaneous special register fields.
 *
 *  For each special register, and each field within each register:
 *  XCHAL_<regname>_VALIDMASK is the set of bits defined in the register.
 *  XCHAL_<regname>_<field>_BITS is the number of bits in the field.
 *  XCHAL_<regname>_<field>_NUM is 2^bits, the number of possible values
 *          of the field.
 *  XCHAL_<regname>_<field>_SHIFT is the position of the field within
 *          the register, starting from the least significant bit.
 *
 *  DEPRECATED.  Please use the equivalent macros defined in
 *  <xtensa/corebits.h>.  (Note that these have different names.)
 */

/*  DBREAKC (special register number 160):  */
/*  PS (special register number 230):  */
/*  EXCCAUSE (special register number 232):  */
/*  DEBUGCAUSE (special register number 233):  */

/*----------------------------------------------------------------------
                TIMERS
  ----------------------------------------------------------------------*/

/*#define XCHAL_HAVE_TIMERS     XCHAL_HAVE_CCOUNT*/

/*----------------------------------------------------------------------
            INTERNAL I/D RAM/ROMs and XLMI
  ----------------------------------------------------------------------*/

/*----------------------------------------------------------------------
                CACHE
  ----------------------------------------------------------------------*/

/*  Default PREFCTL value to enable prefetch.  */
#if XCHAL_HW_MIN_VERSION < XTENSA_HWVERSION_RE_2012_0
#elif XCHAL_HW_MIN_VERSION < XTENSA_HWVERSION_RF_2014_0
#elif ((XCHAL_PREFETCH_ENTRIES >= 16) && XCHAL_HAVE_CACHE_BLOCKOPS)
#elif ((XCHAL_PREFETCH_ENTRIES >= 8) && XCHAL_HAVE_CACHE_BLOCKOPS)
#else
#endif

/*  Max for both I-cache and D-cache (used for general alignment):  */
#if XCHAL_ICACHE_LINESIZE > XCHAL_DCACHE_LINESIZE
#else
#endif
/*  Max for both I and D caches (used for cache-coherency page alignment):  */
#if XCHAL_ICACHE_SETWIDTH > XCHAL_DCACHE_SETWIDTH
#else
#endif

/*  Instruction cache tag bits:  */
#if XCHAL_ICACHE_WAYS > 1
#else
#endif
#if XCHAL_ICACHE_LINE_LOCKABLE
#else
#endif
/*  Data cache tag bits:  */
#if XCHAL_DCACHE_WAYS > 1
#else
#endif
#if XCHAL_DCACHE_IS_WRITEBACK
#else
#endif
#if XCHAL_DCACHE_LINE_LOCKABLE
#else
#endif

/*  Whether MEMCTL register has anything useful  */
#define XCHAL_USE_MEMCTL        (((XCHAL_LOOP_BUFFER_SIZE > 0)  ||      \
                    XCHAL_DCACHE_IS_COHERENT    ||      \
                    XCHAL_HAVE_ICACHE_DYN_WAYS  ||      \
                    XCHAL_HAVE_DCACHE_DYN_WAYS) &&      \
                    (XCHAL_HW_MIN_VERSION >= XTENSA_HWVERSION_RE_2012_0))

#if XCHAL_DCACHE_IS_COHERENT
#else
#endif

#if (XCHAL_LOOP_BUFFER_SIZE == 0) || XCHAL_ERRATUM_453
#define _MEMCTL_L0IBUF_EN       0x00        /* No loop buffer or don't enable */
#else
#define _MEMCTL_L0IBUF_EN       0x01        /* Enable loop buffer */
#endif

/*  Default MEMCTL values:  */
#if XCHAL_HAVE_ICACHE_DYN_WAYS || XCHAL_HAVE_DCACHE_DYN_WAYS
#define XCHAL_CACHE_MEMCTL_DEFAULT  (0xFFFFFF00 | _MEMCTL_L0IBUF_EN)
#else
#define XCHAL_CACHE_MEMCTL_DEFAULT  (0x00000000 | _MEMCTL_L0IBUF_EN)
#endif

/*----------------------------------------------------------------------
                MMU
  ----------------------------------------------------------------------*/

/*  See <xtensa/config/core-matmap.h> for more details.  */

/*  Has different semantic in open source headers (where it means HAVE_PTP_MMU),
    so comment out starting with RB-2008.3 release; later, might get
    get reintroduced as a synonym for XCHAL_HAVE_PTP_MMU instead:  */
/*#define XCHAL_HAVE_MMU        XCHAL_HAVE_TLBS*/   /* (DEPRECATED; use XCHAL_HAVE_TLBS instead) */

/*  Indexing macros:  */
/*
 *  Example use:  XCHAL_ITLB_SET(XCHAL_ITLB_ARF_SET0,ENTRIES)
 *  to get the value of XCHAL_ITLB_SET<n>_ENTRIES where <n> is the first auto-refill set.
 */

/*  Number of entries per autorefill way:  */

/*
 *  Determine whether we have a full MMU (with Page Table and Protection)
 *  usable for an MMU-based OS:
 */

/*
 *  For full MMUs, report kernel RAM segment and kernel I/O segment static page mappings:
 */
#if XCHAL_HAVE_PTP_MMU && !XCHAL_HAVE_SPANNING_WAY
/* define XCHAL_SEG_MAPPABLE2_xxx if more areas present, sorted in order of descending size.  */
#endif

/*----------------------------------------------------------------------
                MISC
  ----------------------------------------------------------------------*/

/*  Data alignment required if used for instructions:  */
#if XCHAL_INST_FETCH_WIDTH > XCHAL_DATA_WIDTH
#else
#endif

/*
 *  Names kept for backward compatibility.
 *  (Here "RELEASE" is now a misnomer; these are product *versions*, not the releases
 *   under which they are released.  In the T10##.# era there was no distinction.)
 */

/*----------------------------------------------------------------------
            COPROCESSORS and EXTRA STATE
  ----------------------------------------------------------------------*/

#define XCHAL_EXTRA_SA_SIZE     XCHAL_NCP_SA_SIZE
#define XCHAL_EXTRA_SA_ALIGN        XCHAL_NCP_SA_ALIGN

#if defined (_ASMLANGUAGE) || defined (__ASSEMBLER__)

/*  Invoked at start of save area load/store sequence macro to setup macro
 *  internal offsets.  Not usually invoked directly.
 *  continue    0 for 1st sequence, 1 for subsequent consecutive ones.
 *  totofs      offset from original ptr to next load/store location.
 */
.macro  xchal_sa_start  continue totofs
.ifeq \continue
.set   .Lxchal_pofs_, 0    /* offset from original ptr to current \ptr */
.set   .Lxchal_ofs_, 0     /* offset from current \ptr to next load/store location */
.endif
.if \totofs + 1         /* if totofs specified (not -1) */
.set   .Lxchal_ofs_, \totofs - .Lxchal_pofs_   /* specific offset from original ptr */
.endif
.endm

/*  Align portion of save area and bring ptr in range if necessary.
 *  Used by save area load/store sequences.  Not usually invoked directly.
 *  Allows combining multiple (sub-)sequences arbitrarily.
 *  ptr     pointer to save area (may be off, see .Lxchal_pofs_)
 *  minofs,maxofs   range of offset from cur ptr to next load/store loc;
 *          minofs <= 0 <= maxofs  (0 must always be valid offset)
 *          range must be within +/- 30kB or so.
 *  ofsalign    alignment granularity of minofs .. maxofs (pow of 2)
 *          (restriction on offset from ptr to next load/store loc)
 *  totalign    align from orig ptr to next load/store loc (pow of 2)
 */
.macro  xchal_sa_align  ptr minofs maxofs ofsalign totalign
/*  First align where we start accessing the next register
 *  per \totalign relative to original ptr (i.e. start of the save area):
 */
.set    .Lxchal_ofs_, ((.Lxchal_pofs_ + .Lxchal_ofs_ + \totalign - 1) & -\totalign) - .Lxchal_pofs_
/*  If necessary, adjust \ptr to bring .Lxchal_ofs_ in acceptable range:  */
.if (((\maxofs) - .Lxchal_ofs_) & 0xC0000000) | ((.Lxchal_ofs_ - (\minofs)) & 0xC0000000) | (.Lxchal_ofs_ & (\ofsalign - 1))
.set   .Ligmask, 0xFFFFFFFF    /* TODO: optimize to addmi, per aligns and .Lxchal_ofs_ */
addi   \ptr, \ptr, (.Lxchal_ofs_ & .Ligmask)
.set   .Lxchal_pofs_, .Lxchal_pofs_ + (.Lxchal_ofs_ & .Ligmask)
.set   .Lxchal_ofs_, (.Lxchal_ofs_ & ~.Ligmask)
.endif
.endm
/*
 *  We could optimize for addi to expand to only addmi instead of
 *  "addmi;addi", where possible.  Here's a partial example how:
 * .set .Lmaxmask, -(\ofsalign) & -(\totalign)
 * .if (((\maxofs) + ~.Lmaxmask + 1) & 0xFFFFFF00) && ((.Lxchal_ofs_ & ~.Lmaxmask) == 0)
 *  .set    .Ligmask, 0xFFFFFF00
 * .elif ... ditto for negative ofs range ...
 *  .set .Ligmask, 0xFFFFFF00
 *  .set ... adjust per offset ...
 * .else
 *  .set .Ligmask, 0xFFFFFFFF
 * .endif
 */

/*  Invoke this after xchal_XXX_{load,store} macros to restore \ptr.  */
.macro  xchal_sa_ptr_restore    ptr
.if .Lxchal_pofs_
addi   \ptr, \ptr, - .Lxchal_pofs_
.set   .Lxchal_ofs_, .Lxchal_ofs_ + .Lxchal_pofs_
.set   .Lxchal_pofs_, 0
.endif
.endm

/*
 *  Use as eg:
 *  xchal_atmps_store a1, SOMEOFS, XCHAL_SA_NUM_ATMPS, a4, a5
 *  xchal_ncp_load a2, a0,a3,a4,a5
 *  xchal_atmps_load  a1, SOMEOFS, XCHAL_SA_NUM_ATMPS, a4, a5
 *
 *  Specify only the ARs you *haven't* saved/restored already, up to 4.
 *  They *must* be the *last* ARs (in same order) specified to save area
 *  load/store sequences.  In the example above, a0 and a3 were already
 *  saved/restored and unused (thus available) but a4 and a5 were not.
 */
.macro  xchal_atmps_loadstore   inst ptr offset nreq aa = 0 ab = 0 ac = 0 ad = 0
        .set    .Lnsaved_, 0
        .irp    reg, \aa, \ab, \ac, \ad
        .ifeq 0x\reg ; .set .Lnsaved_, .Lnsaved_ + 1 ; .endif
.endr
.set    .Laofs_, 0
.irp    reg, \aa, \ab, \ac, \ad
.ifgt (\nreq) - .Lnsaved_
\inst \reg, \ptr, .Laofs_ + \offset
.set  .Laofs_, .Laofs_ + 4
.set  .Lnsaved_, .Lnsaved_ + 1
.endif
.endr
.endm

/*#define xchal_ncp_load_a2 xchal_ncp_load  a2,a3,a4,a5,a6*/
/*#define xchal_ncp_store_a2    xchal_ncp_store a2,a3,a4,a5,a6*/
#define xchal_cp0_store_a2      xchal_cp0_store  a2,a3,a4,a5,a6
#define xchal_cp0_load_a2       xchal_cp0_load   a2,a3,a4,a5,a6
#define xchal_cp1_store_a2      xchal_cp1_store  a2,a3,a4,a5,a6
#define xchal_cp1_load_a2       xchal_cp1_load   a2,a3,a4,a5,a6
#define xchal_cp2_store_a2      xchal_cp2_store  a2,a3,a4,a5,a6
#define xchal_cp2_load_a2       xchal_cp2_load   a2,a3,a4,a5,a6
#define xchal_cp3_store_a2      xchal_cp3_store  a2,a3,a4,a5,a6
#define xchal_cp3_load_a2       xchal_cp3_load   a2,a3,a4,a5,a6
#define xchal_cp4_store_a2      xchal_cp4_store  a2,a3,a4,a5,a6
#define xchal_cp4_load_a2       xchal_cp4_load   a2,a3,a4,a5,a6
#define xchal_cp5_store_a2      xchal_cp5_store  a2,a3,a4,a5,a6
#define xchal_cp5_load_a2       xchal_cp5_load   a2,a3,a4,a5,a6
#define xchal_cp6_store_a2      xchal_cp6_store  a2,a3,a4,a5,a6
#define xchal_cp6_load_a2       xchal_cp6_load   a2,a3,a4,a5,a6
#define xchal_cp7_store_a2      xchal_cp7_store  a2,a3,a4,a5,a6
#define xchal_cp7_load_a2       xchal_cp7_load   a2,a3,a4,a5,a6

/*  Empty placeholder macros for undefined coprocessors:  */
#if (XCHAL_CP_MASK & ~XCHAL_CP_PORT_MASK) == 0
# if XCHAL_CP0_SA_SIZE == 0
.macro xchal_cp0_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp0_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP1_SA_SIZE == 0
.macro xchal_cp1_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp1_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP2_SA_SIZE == 0
.macro xchal_cp2_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp2_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP3_SA_SIZE == 0
.macro xchal_cp3_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp3_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP4_SA_SIZE == 0
.macro xchal_cp4_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp4_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP5_SA_SIZE == 0
.macro xchal_cp5_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp5_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP6_SA_SIZE == 0
.macro xchal_cp6_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp6_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
# if XCHAL_CP7_SA_SIZE == 0
.macro xchal_cp7_store  p a b c d continue = 0 ofs = -1 select = -1 ; .endm
.macro xchal_cp7_load   p a b c d continue = 0 ofs = -1 select = -1 ; .endm
# endif
#endif

/********************
 *  Macros to create functions that save and restore the state of *any* TIE
 *  coprocessor (by dynamic index).
 */

/*
 *  Macro that expands to the body of a function
 *  that stores the selected coprocessor's state (registers etc).
 *  Entry:  a2 = ptr to save area in which to save cp state
 *      a3 = coprocessor number
 *  Exit:   any register a2-a15 (?) may have been clobbered.
 */
.macro  xchal_cpi_store_funcbody
#if (XCHAL_CP_MASK & ~XCHAL_CP_PORT_MASK)
# if XCHAL_CP0_SA_SIZE
bnez    a3, 99f
xchal_cp0_store_a2
j   90f
99:
# endif
# if XCHAL_CP1_SA_SIZE
bnei    a3, 1, 99f
xchal_cp1_store_a2
j   90f
99:
# endif
# if XCHAL_CP2_SA_SIZE
bnei    a3, 2, 99f
xchal_cp2_store_a2
j   90f
99:
# endif
# if XCHAL_CP3_SA_SIZE
bnei    a3, 3, 99f
xchal_cp3_store_a2
j   90f
99:
# endif
# if XCHAL_CP4_SA_SIZE
bnei    a3, 4, 99f
xchal_cp4_store_a2
j   90f
99:
# endif
# if XCHAL_CP5_SA_SIZE
bnei    a3, 5, 99f
xchal_cp5_store_a2
j   90f
99:
# endif
# if XCHAL_CP6_SA_SIZE
bnei    a3, 6, 99f
xchal_cp6_store_a2
j   90f
99:
# endif
# if XCHAL_CP7_SA_SIZE
bnei    a3, 7, 99f
xchal_cp7_store_a2
j   90f
99:
# endif
90:
#endif
.endm

/*
 *  Macro that expands to the body of a function
 *  that loads the selected coprocessor's state (registers etc).
 *  Entry:  a2 = ptr to save area from which to restore cp state
 *      a3 = coprocessor number
 *  Exit:   any register a2-a15 (?) may have been clobbered.
 */
.macro  xchal_cpi_load_funcbody
#if (XCHAL_CP_MASK & ~XCHAL_CP_PORT_MASK)
# if XCHAL_CP0_SA_SIZE
bnez    a3, 99f
xchal_cp0_load_a2
j   90f
99:
# endif
# if XCHAL_CP1_SA_SIZE
bnei    a3, 1, 99f
xchal_cp1_load_a2
j   90f
99:
# endif
# if XCHAL_CP2_SA_SIZE
bnei    a3, 2, 99f
xchal_cp2_load_a2
j   90f
99:
# endif
# if XCHAL_CP3_SA_SIZE
bnei    a3, 3, 99f
xchal_cp3_load_a2
j   90f
99:
# endif
# if XCHAL_CP4_SA_SIZE
bnei    a3, 4, 99f
xchal_cp4_load_a2
j   90f
99:
# endif
# if XCHAL_CP5_SA_SIZE
bnei    a3, 5, 99f
xchal_cp5_load_a2
j   90f
99:
# endif
# if XCHAL_CP6_SA_SIZE
bnei    a3, 6, 99f
xchal_cp6_load_a2
j   90f
99:
# endif
# if XCHAL_CP7_SA_SIZE
bnei    a3, 7, 99f
xchal_cp7_load_a2
j   90f
99:
# endif
90:
#endif
.endm

#endif /*_ASMLANGUAGE or __ASSEMBLER__*/

/*  Other default macros for undefined coprocessors:  */
#ifndef XCHAL_CP0_NAME
# define XCHAL_CP0_NAME             0
#endif
#ifndef XCHAL_CP1_NAME
# define XCHAL_CP1_NAME             0
#endif
#ifndef XCHAL_CP2_NAME
# define XCHAL_CP2_NAME             0
#endif
#ifndef XCHAL_CP3_NAME
# define XCHAL_CP3_NAME             0
#endif
#ifndef XCHAL_CP4_NAME
# define XCHAL_CP4_NAME             0
#endif
#ifndef XCHAL_CP5_NAME
# define XCHAL_CP5_NAME             0
#endif
#ifndef XCHAL_CP6_NAME
# define XCHAL_CP6_NAME             0
#endif
#ifndef XCHAL_CP7_NAME
# define XCHAL_CP7_NAME             0
#endif

#if XCHAL_CP_MASK == 0
/*  Filler info for unassigned coprocessors, to simplify arrays etc:  */
#define XCHAL_CP0_SA_SIZE               0
#define XCHAL_CP0_SA_ALIGN              1
#define XCHAL_CP1_SA_SIZE               0
#define XCHAL_CP1_SA_ALIGN              1
#define XCHAL_CP2_SA_SIZE               0
#define XCHAL_CP2_SA_ALIGN              1
#define XCHAL_CP3_SA_SIZE               0
#define XCHAL_CP3_SA_ALIGN              1
#define XCHAL_CP4_SA_SIZE               0
#define XCHAL_CP4_SA_ALIGN              1
#define XCHAL_CP5_SA_SIZE               0
#define XCHAL_CP5_SA_ALIGN              1
#define XCHAL_CP6_SA_SIZE               0
#define XCHAL_CP6_SA_ALIGN              1
#define XCHAL_CP7_SA_SIZE               0
#define XCHAL_CP7_SA_ALIGN              1
#endif

/*  Indexing macros:  */

/*  Link-time HAL global variables that report coprocessor numbers by name
    (names are case-preserved from the original TIE):  */
#if !defined(_ASMLANGUAGE) && !defined(_NOCLANGUAGE) && !defined(__ASSEMBLER__)
# define _XCJOIN(a,b)   a ## b
# define XCJOIN(a,b)    _XCJOIN(a,b)
# ifdef XCHAL_CP0_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP0_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP0_IDENT);
# endif
# ifdef XCHAL_CP1_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP1_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP1_IDENT);
# endif
# ifdef XCHAL_CP2_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP2_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP2_IDENT);
# endif
# ifdef XCHAL_CP3_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP3_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP3_IDENT);
# endif
# ifdef XCHAL_CP4_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP4_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP4_IDENT);
# endif
# ifdef XCHAL_CP5_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP5_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP5_IDENT);
# endif
# ifdef XCHAL_CP6_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP6_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP6_IDENT);
# endif
# ifdef XCHAL_CP7_NAME
extern const unsigned char XCJOIN(Xthal_cp_id_, XCHAL_CP7_IDENT);
extern const unsigned int  XCJOIN(Xthal_cp_mask_, XCHAL_CP7_IDENT);
# endif
#endif

/*----------------------------------------------------------------------
                DERIVED
  ----------------------------------------------------------------------*/

#if XCHAL_HAVE_BE
#else
#endif
/*  Belongs in xtensa/hal.h:  */

/*
 *  Because information as to exactly which hardware version is targeted
 *  by a given software build is not always available, compile-time HAL
 *  Hardware-Release "_AT" macros are fuzzy (return 0, 1, or XCHAL_MAYBE):
 *  (Here "RELEASE" is now a misnomer; these are product *versions*, not the releases
 *   under which they are released.  In the T10##.# era there was no distinction.)
 */
#if XCHAL_HW_CONFIGID_RELIABLE
#else
#endif

#endif /*XTENSA_CONFIG_CORE_H*/
