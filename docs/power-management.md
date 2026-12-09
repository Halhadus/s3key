# Power management

CPU frequency scales between 80 and 240 MHz according to load. Automatic Light-sleep and Deep-sleep are disabled to keep USB available.

USB suspend cancels active authorization, clears sessions and turns off the status LED. Resume restores the normal status indication.

## Temperature

Chip temperature is sampled every five seconds. At 75 °C, the CPU frequency limit drops to 80 MHz; it returns to 240 MHz at 65 °C or below. A failed temperature reading also limits the CPU to 80 MHz until a valid reading permits recovery.

## Status

```sh
./s3key health
```

`temperature_c` reports the latest temperature and `peak_temperature_c` the maximum since boot. `temperature_valid` indicates a successful reading; `thermal_throttled` indicates an active thermal frequency limit.

`cpu_current_mhz` reports the CPU frequency during the request; `cpu_min_mhz` and `cpu_max_mhz` report the configured limits. Unavailable readings are `None`. `power_ok` indicates that the PM configuration and CPU clock were read successfully; `usb_suspended` reports USB suspend state.
