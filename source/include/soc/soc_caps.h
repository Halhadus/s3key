/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2019-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

// The long term plan is to have a single soc_caps.h for all peripherals.
// During the refactoring and multichip support development process, we
// separate these information into periph_caps.h for each peripheral and
// include them here to avoid developing conflicts.

/*
 * These defines are parsed and imported as kconfig variables via the script
 * `tools/gen_soc_caps_kconfig/gen_soc_caps_kconfig.py`
 *
 * If this file is changed the script will automatically run the script
 * and generate the kconfig variables as part of the pre-commit hooks.
 *
 * It can also be run manually. For more information, see `${IDF_PATH}/tools/gen_soc_caps_kconfig/README.md`
 */

#pragma once

/*-------------------------- COMMON CAPS ---------------------------------------*/
#define SOC_GPTIMER_SUPPORTED           1
#define SOC_ULP_SUPPORTED               1
#define SOC_SUPPORTS_SECURE_DL_MODE     1
#define SOC_EFUSE_KEY_PURPOSE_FIELD     1
#define SOC_RTC_FAST_MEM_SUPPORTED      1
#define SOC_RTC_SLOW_MEM_SUPPORTED      1
#define SOC_RMT_SUPPORTED               1
#define SOC_MEMPROT_SUPPORTED           1
#define SOC_TOUCH_SENSOR_SUPPORTED      1

/*-------------------------- XTAL CAPS ---------------------------------------*/

/*-------------------------- SOC CAPS ----------------------------------------*/

/*-------------------------- ADC CAPS ----------------------------------------*/
/*!< SAR ADC Module*/

/*!< Digital */
/*!< F_sample = F_digi_con / 2 / interval. F_digi_con = 5M for now. 30 <= interval<= 4095 */

/*!< RTC */

/*!< Calibration */

/*!< ADC power control is shared by PWDET, TempSensor */

/*-------------------------- APB BACKUP DMA CAPS -------------------------------*/

/*-------------------------- BROWNOUT CAPS -----------------------------------*/

/*-------------------------- CACHE CAPS --------------------------------------*/
#define SOC_CACHE_WRITEBACK_SUPPORTED           1
#define SOC_CACHE_FREEZE_SUPPORTED              1

/*-------------------------- CPU CAPS ----------------------------------------*/
#define SOC_CPU_CORES_NUM               2
#define SOC_CPU_INTR_NUM                32

#define SOC_CPU_BREAKPOINTS_NUM             2

/*-------------------------- DIGITAL SIGNATURE CAPS ----------------------------------------*/
/** The maximum length of a Digital Signature in bits. */

/** Initialization vector (IV) length for the RSA key parameter message digest (MD) in bytes. */

/** Maximum wait time for DS parameter decryption key. If overdue, then key error.
    See TRM DS chapter for more details */

/*-------------------------- GDMA CAPS ---------------------------------------*/

/*-------------------------- GPIO CAPS ---------------------------------------*/
// ESP32-S3 has 1 GPIO peripheral
#define SOC_GPIO_PIN_COUNT                 49

// On ESP32-S3, Digital IOs have their own registers to control pullup/down/capability, independent with RTC registers.
// Force hold is a new function of ESP32-S3

// 0~48 valid except 22~25
// No GPIO is input only

// digital I/O pad powered by VDD3P3_CPU or VDD_SPI(GPIO_NUM_26~GPIO_NUM_48)

// The Clock Out signal is binding to the pin's IO_MUX function

/*-------------------------- Dedicated GPIO CAPS -----------------------------*/

/*-------------------------- I2C CAPS ----------------------------------------*/
// ESP32-S3 has 2 I2C

// FSM_RST only resets the FSM, not using it. So SOC_I2C_SUPPORT_HW_FSM_RST not defined.
//ESP32-S3 support hardware clear bus

/*-------------------------- I2S CAPS ----------------------------------------*/

/*-------------------------- LEDC CAPS ---------------------------------------*/

/*-------------------------- MCPWM CAPS --------------------------------------*/

/*-------------------------- MMU CAPS ----------------------------------------*/

/*-------------------------- MPU CAPS ----------------------------------------*/
#define SOC_MPU_CONFIGURABLE_REGIONS_SUPPORTED    0
#define SOC_MPU_MIN_REGION_SIZE                   0x20000000U
#define SOC_MPU_REGION_RO_SUPPORTED               0
#define SOC_MPU_REGION_WO_SUPPORTED               0

/*-------------------------- PCNT CAPS ---------------------------------------*/

/*-------------------------- RMT CAPS ----------------------------------------*/
#define SOC_RMT_GROUPS                        1U /*!< One RMT group */
#define SOC_RMT_CHANNELS_PER_GROUP            8  /*!< Total 8 channels */

/*-------------------------- LCD CAPS ----------------------------------------*/
/* Notes: On esp32-s3, I80 bus and RGB timing generator can't work at the same time */

/*-------------------------- RTC CAPS --------------------------------------*/

/* I/D Cache tag memory retention hardware parameters */

/* RTC_CNTL registers on this SoC are not atomic and require software protection
 * (e.g., spinlocks) when accessed from multiple cores or threads. */

/*-------------------------- RTCIO CAPS --------------------------------------*/
#define SOC_RTCIO_PIN_COUNT   22
#define SOC_RTCIO_INPUT_OUTPUT_SUPPORTED 1  /* This macro indicates that the target has separate RTC IOMUX hardware feature,
                                             * so it supports unique IOMUX configuration (including IE, OE, PU, PD, DRV etc.)
                                             * when the pins are switched to RTC function.
                                             */
// LP IO peripherals have independent clock gating to manage

/*-------------------------- Sigma Delta Modulator CAPS -----------------*/

/*-------------------------- SPI CAPS ----------------------------------------*/
#define SOC_SPI_PERIPH_NUM                  3
#define SOC_SPI_MAX_CS_NUM                  6

// Peripheral supports DIO, DOUT, QIO, or QOUT

// Peripheral supports output given level during its "dummy phase"
#define SOC_MEMSPI_IS_INDEPENDENT                   1
#define SOC_SPI_SUPPORT_OCT                         1

/*-------------------------- SPIRAM CAPS ----------------------------------------*/

/*-------------------------- SYS TIMER CAPS ----------------------------------*/

/*-------------------------- TIMER GROUP CAPS --------------------------------*/
#define SOC_TIMER_GROUPS                  (2)
#define SOC_TIMER_GROUP_TIMERS_PER_GROUP  (2)

/*-------------------------- LP_TIMER CAPS ----------------------------------*/

/*-------------------------- TOUCH SENSOR CAPS -------------------------------*/
#define SOC_TOUCH_SENSOR_VERSION                    (2)  /*!< Hardware version of touch sensor */
#define SOC_TOUCH_SENSOR_NUM                        (15) /*!< 15 Touch channels */
#define SOC_TOUCH_PROXIMITY_MEAS_DONE_SUPPORTED     (1)  /*!< Support touch proximity sensing measure done interrupt type. */

/*-------------------------- TWAI CAPS ---------------------------------------*/

/*-------------------------- UART CAPS ---------------------------------------*/
// ESP32-S3 has 3 UARTs
#define SOC_UART_NUM                (3)
#define SOC_UART_HP_NUM             (3)
#define SOC_UART_FIFO_LEN           (128)      /*!< The UART hardware FIFO length */
// UART has an extra TX_WAIT_SEND state when the FIFO is not empty and XOFF is enabled

#define SOC_UART_WAKEUP_SUPPORT_ACTIVE_THRESH_MODE (1)

/*--------------------------- UHCI CAPS -------------------------------------*/

/*-------------------------- USB CAPS ----------------------------------------*/

/*--------------------------- SHA CAPS ---------------------------------------*/
/* Max amount of bytes in a single DMA operation is 4095,
   for SHA this means that the biggest safe amount of bytes is
   31 blocks of 128 bytes = 3968
*/

/* The SHA engine is able to resume hashing from a user supplied context */

/* Has a centralized DMA, which is shared with all peripherals */

/* Supported HW algorithms */
#define SOC_SHA_SUPPORT_SHA384          (1)
#define SOC_SHA_SUPPORT_SHA512          (1)

/*--------------------------- MPI CAPS ---------------------------------------*/

/*--------------------------- RSA CAPS ---------------------------------------*/

/*-------------------------- AES CAPS -----------------------------------------*/

/* Has a centralized DMA, which is shared with all peripherals */

/*-------------------------- Power Management CAPS ---------------------------*/
#define SOC_PM_SUPPORT_EXT0_WAKEUP      (1)
#define SOC_PM_SUPPORT_EXT1_WAKEUP      (1)

#define SOC_PM_SUPPORT_CPU_PD           (1)
#define SOC_PM_SUPPORT_RTC_PERIPH_PD    (1)
#define SOC_PM_SUPPORT_RC_FAST_PD       (1)
#define SOC_PM_SUPPORT_VDDSDIO_PD       (1)
#define SOC_PM_SUPPORT_MODEM_PD         (1)     /*!<Modem here includes wifi and ble */

#define SOC_PM_CPU_RETENTION_BY_RTCCNTL         (1)

/*--------------------------- CLOCK SUBSYSTEM CAPS -------------------------- */

/*-------------------------- eFuse CAPS----------------------------*/

/*-------------------------- Secure Boot CAPS----------------------------*/
#define SOC_EFUSE_SECURE_BOOT_KEY_DIGESTS   3
#define SOC_SUPPORT_SECURE_BOOT_REVOKE_KEY  1

/*-------------------------- Flash Encryption CAPS----------------------------*/

/*-------------------------- MEMPROT CAPS ------------------------------------*/

/*--------------- PHY REGISTER AND MEMORY SIZE CAPS --------------------------*/

/*--------------- WIFI LIGHT SLEEP CLOCK WIDTH CAPS --------------------------*/

/*-------------------------- SPI MEM CAPS ---------------------------------------*/
#define SOC_SPI_MEM_SUPPORT_FLASH_OPI_MODE                (1)
#define SOC_SPI_MEM_SUPPORT_WRAP                          (1)
#define SOC_SPI_MEM_SUPPORT_CACHE_32BIT_ADDR_MAP          (1)

/*-------------------------- COEXISTENCE HARDWARE PTI CAPS -------------------------------*/

/*-------------------------- EXTERNAL COEXISTENCE CAPS -------------------------------------*/

/*-------------------------- SDMMC CAPS -----------------------------------------*/

/* Card detect, write protect, interrupt use GPIO Matrix on all chips.
 * On ESP32-S3, clock/cmd/data pins use GPIO Matrix as well.
 */
/* Indicates that there is an option to use XTAL clock instead of PLL for SDMMC */
/* Supported host clock delay phase number */

/*-------------------------- Temperature Sensor CAPS -------------------------------------*/

/*------------------------------------ WI-FI CAPS ------------------------------------*/

/*---------------------------------- Bluetooth CAPS ----------------------------------*/

/*-------------------------- ULP CAPS ----------------------------------------*/

/*------------------------------------- PHY CAPS -------------------------------------*/

/*--------------------------- CAM ---------------------------------*/
