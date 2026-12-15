# Power management

Idle work, USB enumeration and status requests run at 80 MHz. FIDO, vault and smart-card processing can raise the CPU frequency to 240 MHz within the thermal limit. Presence and transport waits use 80 MHz and restore the interrupted operation’s frequency afterward. Idle waits gate the CPU clock until USB or a one-shot timer interrupt arrives. SRAM, ROM, cache tags and MMU use automatic clock gating. CPU1 and unused peripherals remain disabled; the radio power domain is isolated and powered down. The entropy source and temperature sensor are powered only while sampling. Automatic Light-sleep and Deep-sleep are disabled to keep USB available.

USB suspend cancels active authorization, clears sessions and turns off the status LED. Resume restores the normal status indication.

## Temperature

Chip temperature is sampled every five seconds. At 75 °C, the CPU frequency limit drops to 80 MHz; it returns to 240 MHz at 65 °C or below. A failed temperature reading also limits the CPU to 80 MHz until a valid reading permits recovery.

## Status

```sh
./s3key health
```

`temperature_c` reports the latest temperature and `peak_temperature_c` the maximum since boot. `temperature_valid` indicates a successful reading; `thermal_throttled` indicates an active thermal frequency limit.

`cpu_current_mhz` reports the CPU frequency during the request; `cpu_min_mhz` and `cpu_max_mhz` report the configured limits. Unavailable readings are `None`. `power_ok` indicates that the CPU clock matches the configured limits; `usb_suspended` reports USB suspend state.
