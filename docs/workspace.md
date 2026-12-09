# Workspace

`workspace/` contains generated files, dependencies, private keys and local tool state. It is excluded from Git and source packages.

| Path | Contents |
| --- | --- |
| `workspace/backups` | Replaced source files and private device/archive backups |
| `workspace/build/firmware` | SDK configuration, ELF, map and signed images |
| `workspace/build/host` | Native protocol, storage and transport test libraries/objects |
| `workspace/build/host-asan` | AddressSanitizer protocol/storage builds |
| `workspace/build/crypto` | Native crypto-service test library/objects |
| `workspace/build/crypto-asan` | AddressSanitizer crypto-service builds |
| `workspace/deps/esp-idf` | Pinned SDK checkout and submodules |
| `workspace/deps/idf-tools` | Compiler, SDK tools and SDK Python environments |
| `workspace/env/python` | Project Python environment |
| `workspace/env/tmp` | Temporary SDK/tool files |
| `workspace/env/pycache` | Python bytecode cache |
| `workspace/env/pip-cache` | Python package cache |
| `workspace/keys` | Owner and per-device secrets |
| `workspace/packages` | Source archives and signed application bundles |
| `workspace/reports` | Explicit test/diagnostic output |
| `workspace/state` | Local tool state |
| `workspace/state/emulation` | Fingerprinted virtual-device fixtures |
| `workspace/keys/emulation` | Disposable virtual HMAC/XTS roots |
| `workspace/build/qemu-*` | Isolated emulator runs, Flash/eFuses and target scratch buffers |
| `workspace/reports/emulation` | Machine-readable emulator test observations |

## External workspace

`S3KEY_WORKSPACE` selects the workspace location. Within the checkout, only paths under `workspace/` are accepted. Set it consistently for setup, builds and CLI use:

```sh
export S3KEY_WORKSPACE=/absolute/path/to/s3key-workspace
python3 tools/setup_workspace.py
"$S3KEY_WORKSPACE/env/python/bin/python" tools/keys.py
"$S3KEY_WORKSPACE/env/python/bin/python" tools/build.py
./s3key info
```

Preserve this workspace when moving the checkout; signing keys and device backups are stored here.

## Signing and device keys

| Key file | Authority |
| --- | --- |
| `keys/update-owner.pem` | ES256 application-update manifest authorization |
| `keys/secure-boot.pem` | Current RSA-3072 ESP image/Secure Boot signing |
| `keys/secure-boot-standby.pem` | Standby RSA-3072 signing authority, provisioned at first secured boot |
| `keys/devices/DEVICE/storage-hmac.bin` | Per-device KEY0 upstream HMAC root |
| `keys/devices/DEVICE/ds-hmac.bin` | Per-device KEY1 Digital Signature HMAC root |
| `keys/devices/DEVICE/flash-xts.bin` | Per-device 64-byte XTS key, KEY2/KEY3 and offline UART recovery |
| Owner-selected DS object path | Encrypted RSA identity parameters prepared by `tools/ds.py` |

`tools/keys.py` creates missing signing keys as encrypted PKCS#8 files and leaves existing files intact. Passphrases must contain at least 12 bytes. Private directories/files use restrictive permissions. The signing keys must match the authorities trusted by the installed firmware and boot chain. Per-device HMAC roots must not be reused between devices. Credential reset does not replace these firmware/hardware trust authorities.

Back up private keys and encrypted credential archives separately from source packages. Decrypted archive JSON contains private credentials. Use separate workspaces for disposable test authority and device authority.

## Build and temporary-file placement

The build tool obtains the SDK environment and sets temporary/cache paths before invoking SDK subprocesses. The resolved `sdkconfig`, generated owner-key header and signed artifacts stay under `build/firmware`.

Source-package application checks file hashes before replacement and backs up changed source paths under `backups/source-*`. It preserves the workspace and Git index.
