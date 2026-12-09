# Capacitive touch

The capacitive pad and presence button perform the same actions, including the five-second reset hold.

## Connection

Connect **GPIO4 to a conductive pad through a 510 Ω series resistor**. Place the resistor close to the board and keep the wire short. Copper foil or a small metal pad can serve as the electrode.

Any unused **GPIO1–GPIO14** can be selected. The touch GPIO must differ from the button and RGB GPIOs.

## Configuration

```sh
workspace/env/python/bin/python tools/build.py menuconfig
```

Under **S3Key**, set **Capacitive user presence GPIO** (default **4**). **Capacitive activation threshold** defaults to **5% of the baseline**: increase it for false activations, or reduce it if touches are not detected. Rebuild and update the firmware after changing these settings.

Keep the pad untouched during power-up calibration. Release both inputs before a new press or touch.
