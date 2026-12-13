/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2022, Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#ifndef TUSB_DEBUG_H_
#define TUSB_DEBUG_H_

//--------------------------------------------------------------------+
// Debug
//--------------------------------------------------------------------+

// CFG_TUSB_DEBUG for debugging
// 0 : no debug
// 1 : print error
// 2 : print warning
// 3 : print info

#ifndef TU_LOG
  #define TU_LOG(n, ...)
  #define TU_LOG_MEM(n, ...)
  #define TU_LOG_BUF(n, ...)
#endif

#ifndef TU_LOG1
  #define TU_LOG1(...)
#endif

#ifndef TU_LOG2
  #define TU_LOG2(...)
#endif

#ifndef TU_LOG3
  #define TU_LOG3(...)
#endif

//--------------------------------------------------------------------+

#endif
