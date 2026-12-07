# Firmware updates

## Trust and versioning

The updater transfers an application over HID vendor command 0x40 into the inactive ESP-IDF OTA slot. The owner ES256 manifest and the ESP image's RSA-3072 signature are independent checks. ROM-rooted boot authentication remains active for every installed image.

| Authority | Location / purpose |
| --- | --- |
| Update owner | `workspace/keys/update-owner.pem`; public key compiled into the application |
| ESP image signers | `workspace/keys/secure-boot.pem` and `secure-boot-standby.pem`; current and standby RSA authorities |
| Firmware version | Three one-byte semantic components, encoded into a 24-bit value |
| Reserved manifest word | Zero; no hardware security-version counter |

The manifest version must match the ESP application descriptor, and project name must be `s3key`. Trusted older versions are accepted; the updater does not compare their version against the running release. Both the descriptor security version and reserved manifest word must be zero. No eFuse version floor is used.

## Build, sign and transfer

Use the signing workspace that matches the installed device. Build and prepare an application bundle:

```sh
workspace/env/python/bin/python tools/build.py
workspace/env/python/bin/python tools/update.py workspace/build/firmware/s3key.bin --version 1.0.0 --output workspace/packages/s3key-1.0.0-update.bin
./s3key update workspace/packages/s3key-1.0.0-update.bin
```

The version argument must match the image's embedded release. The build verifies current and standby RSA signatures; the installed device accepts an image authorized by an unrevoked trusted signer and the current application-update owner.

## Bundle and transfer protocol

A bundle contains a 112-byte header followed by the exact signed ESP image:

| Header field | Encoding |
| --- | --- |
| Magic | `S3U1`, four bytes |
| Image length | Little-endian uint32 |
| Firmware version | Little-endian uint32 |
| Reserved | Little-endian uint32, zero |
| Image digest | SHA-256, 32 bytes |
| Owner signature | ES256 R||S, 64 bytes, over the preceding 48 bytes |

Begin validates the owner signature, bounds and the reserved word before starting an OTA write. Data chunks are ordered and offset-checked; the CLI uses 1920-byte image chunks. Finalize checks complete length/digest, SDK image signature, exact descriptor version and project name before selecting the new slot. Explicit abort and the inactivity timeout release a transfer. A delayed reboot allows acknowledgment to reach the host.

| Vendor operation | Function |
| --- | --- |
| 0 | Read health/status |
| 1 | Authorize/start a manifest |
| 2 | Write the next offset/data chunk |
| 3 | Verify and select the completed image |
| 4 | Schedule reboot after successful completion |
| 6 | Abort transfer |

## Persistence and failure handling

OTA does not write the active slot, journal or Blob banks. A partial transfer does not select the candidate. Startup checks platform, crypto and credential state, initializes USB and services it for at least two seconds before confirming a mounted candidate. Confirmation errors enter recovery. A failed candidate or one that does not mount within 30 seconds requests rollback; a reset before confirmation also triggers SDK rollback. A lost acknowledgment can occur after a successful state change, so inspect the running version before deciding whether a retry is needed.

The HID updater does not replace the bootloader, partition table or signing root. Physical application recovery also supports both OTA slots and OTA-selection reset; see [recovery](recovery.md#application-recovery-over-uart). Bootloader updates use an RSA-signed image from an unrevoked trusted authority, host-side XTS encryption with the device-specific backup key, and secure UART download. `tools/recovery.py` prepares that image and prints the UART commands without contacting hardware. This is a single-copy write, so power interruption requires another UART write rather than application A/B rollback. See [recovery](recovery.md) and [security](../SECURITY.md).
