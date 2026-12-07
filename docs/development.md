# Development

## Build

Install dependencies as described in [installation](installation.md), then create the workspace signing keys and build:

```sh
python3 tools/setup_workspace.py
workspace/env/python/bin/python tools/keys.py
workspace/env/python/bin/python tools/build.py
workspace/env/python/bin/python tools/build.py menuconfig
workspace/env/python/bin/python tools/build.py size
```

Build output is written to `workspace/build/firmware`. The build tool reapplies required security/default settings while preserving compatible GPIO configuration.

## Toolchain and output

Target builds pin ESP-IDF v5.5.6, commit `880a203ae603d08a94d06aa01e0d6761958e5e9e`. Setup verifies the SDK revision, initializes submodules and installs ESP32-S3 tools. Build invocation obtains the SDK environment, sets temporary/cache paths and supplies a generated owner public-key header.

| Output within `workspace/build/firmware` | Contents |
| --- | --- |
| `s3key.elf`, `s3key.map` | Linked firmware and memory/symbol placement |
| `s3key-unsigned.bin` | ESP application before its image signature |
| `s3key.bin` | Signed ESP application image |
| `bootloader/bootloader.bin` | SDK bootloader with the provisioning guard |
| `partition_table/partition-table.bin` | Compiled Flash layout |
| `ota_data_initial.bin`, `flash_args` | SDK installation data/arguments |
| `sdkconfig` | Resolved configuration |
| `generated/` | Public owner-key header and signing defaults |

`tools/verify_build.py` checks target/Flash settings, required crypto/security options, forbidden radio/network components, retained crypto API symbols and the application slot limit. See [device validation](device-validation.md) for hardware acceptance checks.

## Dependencies

Keep protocol logic independent of GPIO, USB controller and Flash drivers. CTAPHID/CCID framing calls shared protocol handlers; TinyUSB callbacks do not run long crypto operations. Keep authorization and storage publication boundaries intact when adding commands.

The target uses ESP-IDF's Mbed TLS port. `third_party/mbedtls3` contains the matching source revision for native service tests. The native protocol peer uses Mbed TLS 2/OpenSSL. BearSSL provides constant-time AES-192 blocks, while Monocypher provides Ed25519/X25519 curve arithmetic. Target Ed25519 routes SHA-512 through the SDK adapter. The TinyUSB component contains the device core, HID class, FreeRTOS OSAL and ESP32-S3 DWC2 driver. Vendored sources can be modified locally; retain notices and record changes in [SOURCES.md](../SOURCES.md). SDK and crypto revisions are pinned for reviewed updates.

`crypto_service.h` and `hardware_crypto.h` define the local service ABI. Linker retention keeps those entry points in the firmware image. Callers are responsible for command, PIN and object authorization.

## Versions and generated metadata

`firmware/release.h` defines `VERSION` and `FIRMWARE_VERSION`. Build verification requires the CMake project version, release macros and application descriptor to agree. The update manifest version must agree with the image for a firmware release. Numeric versions encode three one-byte semantic components.

Update manifest versions follow [updates](updates.md).

`tools/gen_info.py` generates `firmware/info_data.h` from the implemented capability set:

```sh
workspace/env/python/bin/python tools/gen_info.py
workspace/env/python/bin/python tools/gen_info.py --check
```

Update the generated header when changing advertised capabilities.

## Tests and packaging

```sh
workspace/env/python/bin/python tools/static_check.py
workspace/env/python/bin/python tests/run.py --functional --asan
```

Native builds and caches stay under the workspace. The source archive includes the allowlisted source, tests, docs and license files from the working tree; it excludes the workspace, keys and generated caches.

Commit reproducible tests and technical documentation. Keep test output and private material in the workspace. Source/license revisions are recorded in [SOURCES.md](../SOURCES.md); contributor rules are in [CONTRIBUTING.md](../CONTRIBUTING.md).
