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

Build output is written to `workspace/build/firmware`. `menuconfig` edits the board GPIO settings.

## Toolchain and output

The target uses the pinned Xtensa compiler in `tools/toolchain.json`. `tools/target.py` compiles project sources and the bootloader, links each image and creates the Flash artifacts. Signing uses the workspace authorities.

| Output within `workspace/build/firmware` | Contents |
| --- | --- |
| `s3key.elf`, `s3key.map` | Linked firmware and memory/symbol placement |
| `s3key.bin` | Signed ESP application image |
| `bootloader/bootloader.bin` | Signed bootloader with the provisioning guard |
| `partition_table/partition-table.bin` | Compiled Flash layout |
| `ota_data_initial.bin` | Initial A/B selection data |
| `sdkconfig` | Board GPIO settings |
| `generated/` | Public owner-key header |

`tools/verify_build.py` checks the partition table, compile inputs, retained runtime/crypto symbols, image descriptors, signatures and slot limits. See [device validation](device-validation.md) for hardware acceptance checks.

## Source layout

Keep protocol logic independent of GPIO, USB controller and Flash drivers. CTAPHID/CCID framing calls shared protocol handlers; USB callbacks do not run long crypto operations. Keep authorization and storage publication boundaries intact when adding commands.

Mbed TLS in `third_party/mbedtls3` provides crypto composition, RSA and curve operations. Local adapters supply AES, SHA and MPI acceleration. BearSSL handles AES-192; Monocypher supplies Ed25519/X25519 curve arithmetic. Firmware, USB, runtime and drivers are in `source/`; bootloader sources are in `source/bootloader/`. Hardware headers are in `source/include/`. See [SOURCES.md](../SOURCES.md) for licenses.

`crypto_service.h` and `crypto_adapters.h` define the local service ABI. Linker retention keeps those entry points in the firmware image. Callers are responsible for command, PIN and object authorization.

## Versions and generated metadata

`source/release.h` defines `VERSION` and `FIRMWARE_VERSION`. Build verification requires the CMake project version, release macros and application descriptor to agree. The update manifest version must agree with the image for a firmware release. Numeric versions encode three one-byte semantic components.

Update manifest versions follow [updates](updates.md).

`tools/gen_info.py` generates `source/info_data.h` from the implemented capability set:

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
