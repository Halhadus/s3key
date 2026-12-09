# Installation

## Host tools

Use Linux with Python 3.11+, Git, CMake, Ninja, a C compiler and OpenSSL development headers. On Arch Linux:

```sh
sudo pacman -S --needed python git base-devel cmake ninja openssl
```

On Debian or Ubuntu:

```sh
sudo apt-get install python3 python3-venv git build-essential cmake ninja-build libssl-dev
```

From the source checkout, prepare the project environment:

```sh
python3 tools/setup_workspace.py --offline
workspace/env/python/bin/python tests/run.py --functional --asan
```

`--offline` skips SDK/toolchain installation. The initial Python dependency installation needs access to the pinned packages; tests themselves do not use a network. See [workspace](workspace.md) for an external workspace path.

## Target build

```sh
python3 tools/setup_workspace.py
workspace/env/python/bin/python tools/keys.py
workspace/env/python/bin/python tools/build.py
```

Setup installs ESP-IDF v5.5.6 at the pinned commit and the ESP32-S3 tools under the workspace. The build tool prepares the SDK environment and verifies the resulting configuration and image size. `tools/keys.py` creates missing update-owner, current Secure Boot and standby Secure Boot keys as encrypted PKCS#8 files; existing private files are validated and retained.

The image is `workspace/build/firmware/s3key.bin`. The build directory also contains the bootloader, partition table, initial OTA data and SDK-generated `flash_args`. Native USB requires GPIO19/20 wiring. Verify Flash/PSRAM mode, presence GPIO and LED settings against [hardware](hardware.md).

## Device provisioning and first installation

Prepare unique device roots and inspect the planned key allocation:

```sh
workspace/env/python/bin/python tools/provision.py plan
workspace/env/python/bin/python tools/provision.py prepare --device-id DEVICE
```

Back up the per-device directory and all signing keys before programming eFuses. Program KEY0..KEY3 and verify protection as described in [device validation](device-validation.md). The bootloader guard refuses to continue without the required key purposes and read/write protection, before the SDK enables Secure Boot and Flash Encryption.

Use the SDK esptool environment to write a matching bootloader, partition table, initial OTA data and application to a blank, prepared chip. SDK `flash_args` omits the Secure Boot bootloader, so its `0x0` entry must be supplied explicitly. Keep GPIO0 in ROM download mode until the complete matching set has been written:

```sh
/absolute/path/to/sdk-python -m esptool --chip esp32s3 --port PORT --no-stub --before no_reset --after no_reset write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x0 workspace/build/firmware/bootloader/bootloader.bin 0xf000 workspace/build/firmware/partition_table/partition-table.bin 0x10000 workspace/build/firmware/ota_data_initial.bin 0x20000 workspace/build/firmware/s3key.bin
```

Replace the SDK interpreter and port with the installed environment and selected physical device. SDK environments are under `workspace/deps/idf-tools/python_env`. Reset into SPI boot after writing. First boot disables both USB ROM download paths and establishes the two signing digests, release encryption and debug/download policy. Secure UART remains available. This plaintext installation command applies only before Flash Encryption is enabled. An already secured device uses [signed updates](updates.md) or the [pre-encrypted UART recovery](recovery.md) procedure.

After programming, allow access to HID VID/PID `cafe:2876` through a local udev user/group or `uaccess` rule, then inspect the device:

```sh
./s3key health
./s3key info
./s3key set-pin
```

Reload changed udev rules and reconnect. `--path` selects one device when several are present. PC/SC access to the CCID interface is handled by the host smart-card stack.
