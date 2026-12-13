# ESP32-S3 emulation

Espressif QEMU runs the signed ESP32-S3 firmware from a persistent Flash image. ROM authenticates the bootloader, which selects and authenticates the application using the partition table.

## Virtual board

| Property | Value |
| --- | --- |
| Chip configuration | ESP32-S3FH4R2 |
| CPU/machine | Dual-core Xtensa LX7, `esp32s3` |
| Flash | 4 MiB, project partition table, DIO |
| PSRAM size | 2 MiB, QEMU `-m 2M` |
| Virtual time | Instruction-counted, `-icount shift=2,sleep=off`; not cycle accurate |
| Emulator | Espressif `esp_develop_9.2.2_20260417` |
| Debugger | Espressif Xtensa GDB `17.1_20260402`, ESP32-S3 wrapper |
| ROM | QEMU's bundled ESP32-S3 rev0 ROM binary; official `20260528` ROM ELF supplies symbols |

Machine initialization sets `SPI1_MISC` (`0x60002034`) to its documented reset value `0x2` using QEMU's generic loader. This keeps PSRAM CS1 inactive during Flash transactions until firmware selects it. The pinned QEMU SPI1 model omits that reset value.

## Install and run

Install the emulator's Linux shared-library dependencies. On Arch Linux:

```sh
sudo pacman -S --needed libgcrypt glib2 pixman sdl2 libslirp
```

On Debian or Ubuntu:

```sh
sudo apt-get install libgcrypt20 libglib2.0-0 libpixman-1-0 libsdl2-2.0-0 libslirp0
```

Prepare the toolchain, firmware and emulator:

```sh
python3 tools/setup_workspace.py
workspace/env/python/bin/python tools/keys.py
workspace/env/python/bin/python tools/build.py
workspace/env/python/bin/python tools/emulate.py setup
workspace/env/python/bin/python tools/emulate.py prepare
workspace/env/python/bin/python tools/emulate.py test
```

`setup` uses pinned archive checksums for QEMU, GDB and ROM symbols. `--device NAME` selects a virtual device's disposable root identity. An external workspace uses the same `S3KEY_WORKSPACE` convention as other tools.

`S3KEY_TOOLS_PATH` selects an existing toolchain installation.

The [firmware CI workflow](../.github/workflows/firmware.yml) runs emulation on manual dispatch.

The seven-curve crypto test has a ten-minute debugger timeout; smart-card cases allow fifteen minutes for PIN derivation. UART recovery cases use host-paced time without `-icount`, a local TCP serial bridge and real ROM/esptool commands. Each write has a three-minute deadline.

## State and authority

Virtual HMAC/XTS roots are generated under `workspace/keys/emulation/NAME`, separately from `keys/devices`. The virtual chip starts with prepared/protected KEY0..KEY3. The QEMU eFuse backing format is a compact little-endian block representation; an `espefuse --virt` memory image is a different format and is not used as a QEMU eFuse image.

The bootloader programs current/standby signing digests and the security/debug/download policy, including both USB ROM download locks, in the emulated eFuse peripheral. Tests check the persisted fields, protections, digests and zero security-version counter.

Images use the workspace signing authorities; virtual HMAC/XTS roots are separate from device roots. Revocation and corruption tests modify isolated copies of virtual state.

Fixtures are identified by the built image/ELF fingerprint under `workspace/state/emulation/NAME`. Each test run copies them into its own `workspace/build/qemu-*` directory. Keys, target scratch buffers, Flash, eFuses and debugger output remain in the workspace. Results are written under `workspace/reports/emulation`. Repeated runs retain earlier output.

## Test coverage

| Case | Checked behavior |
| --- | --- |
| Missing roots | Bootloader guard stops before the security transition |
| First secured boot | Bootloader enables Secure Boot/Flash Encryption and programs two digest slots in the emulated eFuse peripheral |
| ROM authentication | ROM verification accepts trusted signed/encrypted bootloaders and rejects signature tampering or revoked authorities |
| Standby authority | Revoking the current signer retains the standby boot path |
| Application authentication | Bootloader rejects altered application signatures |
| Image entry | Signed/encrypted image reaches C startup on independent reboots |
| Runtime | Locked memory permissions and interrupt-driven timer wakeups after startup |
| Crypto backend | Target crypto initialization, SHA/AES self-tests, all seven Weierstrass curves with independent ECDSA/ECDH checks, Ed25519, CPU read-protection of secret blocks, eFuse HMAC, storage sealing, MPI RSA and DS signatures |
| Independent checks | Host HMAC/AES-CCM comparisons and RSA verification of target-generated MPI/DS signatures |
| Storage | Encrypted Flash adapter/journal initialization and reload; GetInfo through the compiled CTAP handler |
| Applications | Compiled OpenPGP key import/signing, PIV selection, HOTP generation and object-state reload across authenticated reboots |
| OTA state | Application slot selection, unconfirmed-candidate rollback, confirmation and unchanged eFuses |
| Secure UART recovery | Printed recovery commands execute against ROM with `--no-stub`: bootloader replacement and both-slot application recovery, followed by authenticated reboot and unchanged data/eFuses |

Function tests run C startup through cache, BSS, heap, interrupt and watchdog initialization, then stop before PLL configuration and invoke compiled functions through GDB. Storage tests bind the Flash adapter to the credentials partition. OTA tests exercise application slot state; native updater tests cover the owner-authorized transfer handler. Clock calibration and analog startup require device validation.

The first boot's in-place encrypted application is decrypted and compared byte-for-byte with the signed input. Boot, crypto, storage and OTA cases clone that encrypted Flash and eFuse state. An integrity failure stops those dependent cases and fails the suite.

## Results and scope

Each executed case reports `PASS` or `FAIL`. Failures produce a nonzero exit status; the JSON result includes the error and artifact paths.

The pinned QEMU clock model does not implement the PLL calibration and clock writes required by normal startup. Native register tests cover clock transitions; they do not establish physical timing. USB OTG, RMT, capacitive touch and temperature measurement require device validation. Hardware acceptance checks are listed in [device validation](device-validation.md).

References: [ESP-IDF QEMU guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/tools/qemu.html), [Espressif QEMU feature table](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/README.md), [ESP32-S3 machine](https://github.com/espressif/qemu/blob/40edccac415693c5130f91c01d84176ae6008566/hw/xtensa/esp32s3.c).
