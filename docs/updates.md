# Firmware updates

## Trust and versioning

The updater transfers an application over HID vendor command 0x40 into the inactive application slot. The owner ES256 manifest and the ESP image's RSA-3072 signature are independent checks. ROM-rooted boot authentication remains active for every installed image.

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
workspace/env/python/bin/python tools/update.py workspace/build/firmware/s3key.bin --version 2.1.0 --output workspace/packages/s3key-2.1.0-update.bin
./s3key update workspace/packages/s3key-2.1.0-update.bin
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

Begin validates the owner signature, bounds and the reserved word before starting an OTA write. Data chunks are ordered and offset-checked; the CLI uses 1920-byte image chunks. Finalize checks complete length/digest, ROM-verified image signature, exact descriptor version and project name before selecting the new slot. Explicit abort and the inactivity timeout release a transfer. A delayed reboot allows acknowledgment to reach the host.

| Vendor operation | Function |
| --- | --- |
| 0 | Read health/status |
| 1 | Authorize/start a manifest |
| 2 | Write the next offset/data chunk |
| 3 | Verify and select the completed image |
| 4 | Schedule reboot after successful completion |
| 6 | Abort transfer |

## Startup confirmation

A pending candidate checks platform security, crypto self-tests and both data stores before confirmation. Store checks are read-only; blank storage is accepted for first initialization. USB must mount and run for at least two seconds before the candidate is confirmed. FIDO storage is then loaded or initialized, and normal commands are enabled. Object storage opens on the first smart-card request.

Failed startup validation, a reset before confirmation or a candidate that remains unmounted for 30 seconds triggers bootloader rollback. Confirmation or storage-initialization errors enter recovery. Store authentication failures never cause an automatic credential reset.

## Transfer interruption

The transfer writes only the inactive application slot. A partial transfer leaves the candidate unselected; reconnect and resend the bundle from the beginning. If acknowledgment was lost after finalization, inspect GetInfo and health before retrying. Rollback requires a valid trusted image in the previous slot. When image validation selects the other slot, the bootloader updates OTA selection to match the loaded image. Data partitions and device roots are preserved.

## Bootloader recovery

Bootloader replacement and application recovery when HID is unavailable use [secure UART recovery](recovery.md#uart-and-bootloader-recovery), with a trusted RSA signer and the device's XTS backup key. Bootloader replacement has no A/B fallback.
