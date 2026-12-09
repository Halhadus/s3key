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
