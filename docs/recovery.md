# Recovery

## Identify the state

Use `./s3key health` and `./s3key info` when application USB is available. Health identifies startup/crypto/store faults and security flags. A red LED indicates recovery or a crypto fault.

| Condition | Available path |
| --- | --- |
| Application OTA interrupted or acknowledgment lost | [Inspect the running version and restart the authorized transfer](updates.md#transfer-interruption) |
| Unconfirmed candidate fails startup | SDK rollback to an eligible previous application |
| FIDO store failure (`boot_status` 6) | Early CTAP reset can reinitialize storage after explicit long-touch approval |
| Application-object failure (`boot_status` 8) | Recovery mode; no automatic erase. FIDO reset does not clear the object partition |
| FIDO PIN retries exhausted | FIDO reset, with loss of existing FIDO credential validity |
| Bootloader update or failed Flash bootloader | Physical secure UART, retained device-specific XTS key and an image signed by an unrevoked trusted signer |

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

The tool verifies the image's signing authority, chip configuration and size, then prepares ciphertext for Flash address `0x0` under `workspace/packages/DEVICE`. It prints the expected signing-key digest and UART commands. `--image` selects an existing signed bootloader; `--key` selects its trusted signing key. The command does not open a serial port.

Enter physical UART download mode and run the printed `get_security_info` command. Check Secure Boot, Flash Encryption, Secure Download, key purposes and revocation flags against the provisioning record; the response does not contain digest bytes. Then run the printed `write_flash` command. It writes the prepared ciphertext at `0x0` with `--no-stub`, no compression and unchanged Flash header settings. Its `--force` argument permits writing the already encrypted input.

Bootloader recovery preserves the applications and data partitions. The signed bootloader must fit below the fixed partition table at `0xf000` and use the device's trusted signing policy.

### Application recovery over UART

Use a bootloader that establishes the required USB ROM download locks; replace it first if those eFuses are not set. To replace the application when HID is unavailable:

```sh
workspace/env/python/bin/python tools/recovery.py --application --device-id DEVICE --port PORT
```

`--image` selects an existing signed application; otherwise the current build is used. The tool verifies its identity, version, layout and signing authority, then prepares separate ciphertext for `ota_0` at `0x20000`, `ota_1` at `0x160000`, and empty OTA-selection data at `0x10000`.

With the device in secure UART download mode, run the printed status command and check its security policy against the provisioning record. The next command writes both application slots; the final command resets OTA selection. Keep the device in ROM download until all commands finish, then reset with BOOT released. Empty OTA selection boots `ota_0`. Bootloader, partition table and credential/object data are preserved.

Both application slots are replaced using RSA trust and the device's XTS key. The owner manifest and application A/B fallback belong to the HID update flow; an interrupted UART write may require another recovery attempt.

### Interruption and rollback limits

The Flash bootloader has one primary copy in this layout. A failed or interrupted write can stop SPI boot; re-enter ROM over UART and write a known-good signed/pre-encrypted bootloader again. Retain that recovery image and the adapter before starting. There is no bootloader A/B confirmation in this flow. Secure Download cannot read back Flash for a host hash check; verify boot, health and the expected firmware version afterward.

ROM requires an unrevoked trusted signature. Signing-key revocation is irreversible; preserve at least one trusted recovery signer.

## Workspace recovery

Retain private signing keys, per-device HMAC roots and XTS keys, approved signed bootloaders/applications and encrypted credential archives. Build directories are disposable; key files are not. Source updates create backups of replaced paths under `workspace/backups/source-*` and stop on unknown source hashes. Resolve a conflict against the package without replacing the signing workspace.
