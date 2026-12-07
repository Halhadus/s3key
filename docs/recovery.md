# Recovery

## Identify the state

Use `./s3key health` and `./s3key info` when application USB is available. Health identifies startup/crypto/store faults and security flags. A red LED indicates recovery or a crypto fault.

| Condition | Available path |
| --- | --- |
| Partial application OTA | Retry an authorized bundle; the inactive candidate is not selected until finalization |
| Unconfirmed candidate fails startup | SDK rollback to an eligible previous application |
| FIDO store failure | Early CTAP reset can reinitialize storage after explicit long-touch approval |
| FIDO PIN retries exhausted | FIDO reset, with loss of existing FIDO credential validity |
| Bootloader update or failed Flash bootloader | Physical secure UART, retained device-specific XTS key and an image signed by an unrevoked trusted signer |

## Application update interruption

Reconnect the device, inspect its running state and retry the owner-authorized application bundle from the beginning. The updater has bounded transfer state and a timeout. A candidate is selected only after complete validation. Credential storage is outside both application slots.

If a completed update selected a candidate but its acknowledgment was lost, the device may boot the new image. Verify GetInfo's firmware version and health before assuming that the transfer failed. The previous slot must contain a valid, trusted image for rollback to succeed.

## Credential reset and archive restore

Request reset during the first ten seconds after power-up. Supply a fresh release followed by a continuous five-second hold. FIDO reset invalidates resident/nonresident credentials, FIDO PIN/token state, archive policy and preview-signing handles. OpenPGP, PIV and OATH have separate reset procedures. It does not reset eFuses, Flash Encryption keys or firmware signing trust.

After reset, set a PIN and import an eligible archive if required. Device-bound credentials must be re-enrolled. An archive containing the global Large Blob array requires an empty destination. Preserve its matching keys and complete array together; a credential alone cannot reconstruct lost extension secrets.

## UART and bootloader recovery

The bootloader disables both ROM USB download paths and retains Secure UART Download. The application HID updater remains available for signed application bundles.

### Required authority

Preserve `workspace/keys/secure-boot.pem`, an approved signed bootloader, and the matching device's `workspace/keys/devices/DEVICE/flash-xts.bin`. The 64-byte XTS-AES-256 key must have been programmed into KEY2/KEY3 before the first secured boot. Keep a protected offline backup and a reliable mapping from physical device to device ID.

Release mode disables ROM encryption of newly supplied plaintext. Secure Download also forbids arbitrary RAM stubs, memory/register reads and full eFuse inspection. UART therefore receives ciphertext already encrypted on the host for the exact Flash address. Do not use plaintext `idf.py flash`, `--encrypt`, full-chip erase or a different device's ciphertext on an encrypted device. Secure Download does not expose enough information to prove that a selected backup key belongs to the connected device; provisioning records and physical identification remain necessary.

### Prepare an update

Build the firmware using the same trusted signing workspace, then prepare only its bootloader:

```sh
workspace/env/python/bin/python tools/build.py
workspace/env/python/bin/python tools/recovery.py --device-id DEVICE --port PORT
```

Preparation is offline: it checks the required security configuration, ESP32-S3/DIO/4 MiB header, bootloader descriptor and size below `0xf000`; verifies the RSA-3072 Secure Boot signature, embedded public key and ROM arithmetic parameters; encrypts a stable copy at Flash address `0x0`; and decrypts it locally to verify the round trip. It prints the expected Secure Boot key digest for comparison with the provisioning record. Output stays under `workspace/packages`. An existing identical result is retained; different ciphertext at the same output path is rejected. `--image` selects an archived signed bootloader and `--key` its trusted signing key.

The tool prints two commands and never opens a serial port. First run its `get_security_info` command in physical UART download mode. Require Secure Boot, Flash Encryption, Secure Download, the expected key purposes and an eligible signing digest. Its summary reports flags/purposes/revocations, not secret keys or the digest bytes. After checking these against the device's provisioning identity, run the printed `write_flash` command. It writes only the prepared ciphertext at `0x0`, with `--no-stub`, no compression and Flash header settings kept unchanged. `--force` bypasses esptool's plaintext-write protection specifically because this input is already encrypted.

For bootloader recovery, only the bootloader sectors are rewritten; application slots, partition table, journal and Blob banks are untouched. Recovery images must use layout 1 and the device's trusted signing policy. The partition-table offset is fixed at `0xf000`; the signed bootloader must fit below it.

### Application recovery over UART

Use a bootloader that establishes the required USB ROM download locks; replace it first if those eFuses are not set. To replace the application when HID is unavailable:

```sh
workspace/env/python/bin/python tools/recovery.py --application --device-id DEVICE --port PORT
```

`--image` selects a previously signed application; otherwise the current build is used. Preparation validates the chip/Flash header, application descriptor, `s3key` project, semantic version and zero security version, then verifies RSA trust and the encryption round trip. It creates separate ciphertext for `ota_0` at `0x20000`, `ota_1` at `0x160000`, and empty encrypted OTA-selection data at `0x10000`.

With the device in secure UART download mode, run the printed status command and check its security policy against the provisioning record. The next command writes both application slots; the final command resets OTA selection. Keep the device in ROM download until all commands finish, then reset with BOOT released. Empty OTA selection boots `ota_0`. Bootloader, partition table and credential/object data are preserved.

This is physical recovery with the device's XTS backup and a trusted RSA signer. It does not require an ES256 owner manifest and does not preserve the previous application as an A/B fallback. An interrupted write may require another UART recovery. Normal HID updates retain their owner authorization and A/B confirmation.

### Interruption and rollback limits

The Flash bootloader has one primary copy in this layout. A failed or interrupted write can stop SPI boot; re-enter ROM over UART and write a known-good signed/pre-encrypted bootloader again. Retain that recovery image and the adapter before starting. There is no bootloader A/B confirmation in this flow. Secure Download cannot read back Flash for a host hash check; verify boot, health and the expected firmware version afterward.

ROM requires an unrevoked trusted signature. Signing-key revocation is irreversible; preserve at least one trusted recovery signer.

## Workspace recovery

Retain private signing keys, per-device HMAC roots and XTS keys, approved signed bootloaders/applications and encrypted credential archives. Build directories are disposable; key files are not. Source updates create backups of replaced paths under `workspace/backups/source-*` and stop on unknown source hashes. Resolve a conflict against the package without replacing the signing workspace.

Keep device observations and private recovery data outside the committed source tree.
