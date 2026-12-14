# Hardware

## Electrical interfaces

The firmware targets ESP32-S3FH4R2 with 4 MiB Flash and 2 MiB PSRAM. USB operation requires a connector wired to the native USB OTG pins, stable power and the configured user-presence input.

| Signal | Configuration | Purpose |
| --- | --- | --- |
| USB D− / D+ | GPIO19 / GPIO20 | Native full-speed HID and CCID |
| Presence input | `S3KEY_PRESENCE_GPIO`, default GPIO0 | Active-low button with pull-up |
| Capacitive input | `S3KEY_TOUCH_GPIO`, default GPIO4 | TOUCH4 electrode through a 510 Ω series resistor |
| RGB output | `S3KEY_RGB_GPIO`, default GPIO21 | WS2812 status LED |
| RGB byte order | `S3KEY_RGB_GRB`, default disabled | RGB ordering; enable for GRB LEDs |
| Second button | `S3KEY_SECOND_BUTTON_GPIO`, default `-1` | Optional active-low exclusion input |
| EN / reset | Hardware reset signal | Restarts the chip |
| UART0 TX / RX | GPIO43 / GPIO44 | Physical secure ROM recovery with a 3.3 V logic adapter |

Configure the GPIOs with `tools/build.py menuconfig`. Set the RGB GPIO to `-1` to disable the LED. Button, touch and RGB GPIOs must be distinct. USB GPIO19/20 cannot be assigned to the buttons or RGB output. The touch input uses GPIO1–GPIO14; see [capacitive touch](capacitive-touch.md) for wiring and sensitivity settings. Check the complete pin assignment for Flash, PSRAM and strapping functions before changing it.

## Button and LED behavior

| Indication | Meaning |
| --- | --- |
| Green | Idle |
| Blinking amber | User presence requested |
| Blinking purple | WINK, three seconds |
| Red | Recovery state or crypto fault |

Presence requires both inputs released followed by a new button press or capacitive touch, with 25 ms debounce. An input already held when the operation starts cannot approve it. Reset uses the same release rule and a continuous five-second hold. The reset request must begin in the first ten seconds after power-up.

A configured second input prevents a simultaneous presence approval.

## Hardware services

| Hardware | Project use |
| --- | --- |
| CPU0, interrupt matrix and SYSTIMER | Startup, exception handling, cooperative event loop, deadlines and one-shot wake-up |
| ROM and Flash controller | Image authentication, encrypted Flash access and secure UART recovery |
| Secure Boot V2 and eFuse protection | RSA-PSS-3072 boot authentication and protected storage, DS, XTS and signing roots |
| XTS-AES-256 | Flash and PSRAM encryption |
| AES, SHA and RSA/MPI engines | [Crypto services](crypto.md), including hardware modular multiplication |
| HMAC and Digital Signature engines | KEY0 storage sealing and KEY1-backed OpenPGP/PIV RSA operations |
| RNG and SAR entropy source | Entropy collection and HMAC-DRBG reseeding; powered during collection |
| SRAM PMS and stack guard | Executable instruction memory, non-executable data and a 256-byte guard below the 24 KiB stack |
| External-memory ACE/PMS | Executable application mapping, non-executable data partitions/PSRAM and denial of cached Flash writes |
| Peripheral PMS and VECBASE lock | Restricted peripheral access and a fixed exception-vector base |
| MMU and caches | Application/PSRAM mappings and synchronization around Flash operations |
| 2 MiB PSRAM | Startup memory check and 32 KiB Large Blob staging |
| Timer-group, RTC and super watchdogs | Reset on stalled execution |
| Brownout and clock-glitch detectors | Reset on supply or clock faults |
| Factory calibration eFuses | Regulator settings and temperature conversion |
| Temperature sensor and clock controls | [Thermal limits, frequency scaling and idle waiting](power-management.md) |
| USB OTG full-speed PHY/core | FIDO HID, CCID, endpoint interrupts and suspend/resume |
| GPIO matrix, pulls and glitch filters | Presence buttons and RGB routing |
| RTC touch | On-demand presence measurements on GPIO1–GPIO14 |
| RMT | WS2812 status output; clock disabled between transmissions |

## Unused facilities

| Hardware | Configuration |
| --- | --- |
| CPU1, SIMD/DSP, ULP and World Controller switching | CPU0/World0 execution; CPU1 inactive; World1 access denied |
| GDMA and AES/SHA DMA | Register/FIFO transfers; unused DMA masters denied memory access |
| JTAG, trace, data breakpoints and performance counters | Debug permanently disabled; no runtime tracing or profiling |
| Flash QIO/QPI/Octal, DTR and ECC | Flash uses DIO at 80 MHz; PSRAM uses QPI |
| Light-sleep, Deep-sleep, RTC/ULP wake and touch wake | CPU WAITI preserves the active USB connection |
| External 32 kHz clock and RTC time retention | OATH receives its time/counter challenge from the host |
| HMAC debug re-enable and extra key purposes | Debug lock and eFuse key allocation are fixed; see [security](../SECURITY.md#provisioning-and-trust) |
| Secure-version counter and automatic signer revocation | Disabled by [update policy](updates.md#trust-and-versioning) |
| ADC measurement and continuous/DMA sampling | SAR ADC is used for entropy |
| Wi-Fi, Bluetooth, SDIO, SD/MMC, SPI2/3, I2C, I2S, LCD/camera, TWAI, PCNT, LEDC and MCPWM | Disabled |
| NFC and external USB high-speed PHY | Not fitted |

## References

- [ESP32-S3 Technical Reference Manual](https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf).
- [ESP32-S3 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf).
- [ESP32-S3 errata](https://www.espressif.com/sites/default/files/documentation/esp32-s3_errata_en.pdf).
- [Espressif security advisories](https://www.espressif.com/en/support/documents/advisories).
