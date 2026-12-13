/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#pragma once
#define TU_STRING(x)          #x                  ///< stringify without expand
#define TU_XSTRING(x)         TU_STRING(x)        ///< expand then stringify
#define TU_STRCAT(a, b)       a##b                ///< concat without expand
#define TU_XSTRCAT(a, b)      TU_STRCAT(a, b)     ///< expand then concat

#if defined __COUNTER__ && __COUNTER__ != __COUNTER__
  #define TU_COUNTER __COUNTER__
#else
  #define TU_COUNTER __LINE__
#endif

// Compile-time Assert
#if defined (__cplusplus) && __cplusplus >= 201103L
  #define TU_VERIFY_STATIC   static_assert
#elif defined (__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
  #define TU_VERIFY_STATIC   _Static_assert
#else
  #define TU_VERIFY_STATIC(const_expr, _mess) enum { TU_XSTRCAT(_verify_static_, TU_COUNTER) = 1/(!!(const_expr)) }
#endif

#define TU_LITTLE_ENDIAN (0x12u)
#define TU_BIG_ENDIAN (0x21u)

#define TU_BITFIELD_LE (0x34u)
#define TU_BITFIELD_BE (0x43u)

/*------------------------------------------------------------------*/
#define TU_GET_3RD_ARG(arg1, arg2, arg3, ...)        arg3

//--------------------------------------------------------------------+
// Compiler Attribute Abstraction
//--------------------------------------------------------------------+
#if defined(__GNUC__) || defined(__ICCARM__) || defined(__TI_COMPILER_VERSION__)

  #define TU_ATTR_ALIGNED(Bytes)    __attribute__((aligned(Bytes)))
  #define TU_ATTR_PACKED            __attribute__((packed))
  #define TU_ATTR_WEAK              __attribute__((weak))
  #ifndef TU_ATTR_ALWAYS_INLINE                                            // allow to override for debug
    #define TU_ATTR_ALWAYS_INLINE __attribute__((always_inline))
  #endif
  #define TU_ATTR_NOINLINE              __attribute__ ((noinline))
  #define TU_ATTR_DEPRECATED(mess)      __attribute__ ((deprecated(mess))) // warn if function with this attribute is used

  #define TU_ATTR_PACKED_BEGIN
  #define TU_ATTR_PACKED_END
  #define TU_ATTR_BIT_FIELD_ORDER_BEGIN
  #define TU_ATTR_BIT_FIELD_ORDER_END

// Compiler byte order.
  #if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    #define TU_BYTE_ORDER TU_LITTLE_ENDIAN
    #define TU_BITFIELD_ORDER TU_BITFIELD_LE
  #else
    #define TU_BYTE_ORDER TU_BIG_ENDIAN
    #define TU_BITFIELD_ORDER TU_BITFIELD_BE
  #endif

    #define TU_BSWAP16(u16) (__builtin_bswap16(u16))

#else
  #error "Compiler attribute porting is required"
#endif

#if (TU_BYTE_ORDER == TU_LITTLE_ENDIAN)
  #define tu_le16toh(u16) (u16)

#elif (TU_BYTE_ORDER == TU_BIG_ENDIAN)
  #define tu_le16toh(u16) (TU_BSWAP16(u16))

#else
  #error Byte order is undefined
#endif
