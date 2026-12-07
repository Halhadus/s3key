# Device validation

## Deployment prerequisites

Validate the physical interfaces, prepared roots and secure UART recovery on the selected hardware. Use a disposable device and credential set for reset, interruption and provisioning checks. The bootloader guard blocks the security transition if the four secret-key blocks are missing their required purpose or protection.

Retain the signing workspace, per-device HMAC roots and 64-byte Flash Encryption key, approved signed bootloaders and an eligible credential archive. Keep recoverability secrets in an encrypted offline backup with controlled access. Confirm accessible UART and the recovery constraints of the intended eFuse configuration.

## Device acceptance checks

| Area | Required device observation |
| --- | --- |
| Memory and wiring | Chip/revision, 4 MiB Flash, 2 MiB PSRAM, Flash mode and configured native USB/GPIO connections |
| USB interfaces | HID and CCID enumeration, WebAuthn/U2F, PC/SC APDUs, disconnect/suspend and abort behavior |
| Presence | Fresh-release rule, debounce, rejection of a held button, five-second reset hold and second-input exclusion |
| Status | Idle/presence/recovery LED states and WINK |
| Credentials | ES256/Ed25519/ES384 signatures, resident management, PIN1/2 and extension interoperability |
| Persistent metadata | PPUAT/read-only enumeration, identifier policy and store-state changes |
| Signing | ARKG derivation/verification, distinct signing handle, UP/UV policy and malformed ticket rejection |
| Storage | Power interruption during FIDO/object commit, compaction, multi-object publication, Blob publication and archive import |
| Smart-card applications | GnuPG/OpenSC/PCSC interoperability, key import/generation/signing, PIN retries and application isolation, OATH RFC vectors/counter persistence and PIV certificate operations |
| Randomness | Entropy availability with RF disabled, reseeding and failure handling during key generation |
| Hardware crypto | Known-answer outputs, SHA-512/t, a correctly provisioned DS object and independently verified signatures |
| OTA | Rejection before erase, complete transfer, state preservation, failed-startup rollback and valid-image confirmation |
| Hardware trust | KEY0..KEY3 purposes/protection, current/standby Secure Boot digests, release Flash Encryption, disabled debug and both USB ROM download paths disabled |
| Recovery | Secure UART behavior under the final eFuses and an eligible approved recovery image |
| Update policy | Owner-authorized versions accepted without a version floor; malformed/reserved-word bundles rejected |
| Flash usage | Program/erase counts, compaction latency and endurance under the intended PIN/OTP workload |

The firmware's startup checks cover selected crypto known-answer/signature tests and platform/store prerequisites before OTA confirmation.

## Provisioning sequence

`tools/provision.py plan` describes intended key allocation. `prepare --device-id DEVICE` creates per-device storage/DS roots and a 64-byte XTS key with private permissions; rerunning it preserves existing keys. Make and verify an offline backup before programming the chip. `summary --port PORT` reads eFuses while unrestricted ROM download remains available. Secure Download mode later restricts this inspection to `esptool.py get_security_info`.

With the device physically in UART ROM download mode, and only after checking that the intended key blocks are blank:

```sh
workspace/env/python/bin/python tools/provision.py prepare --device-id DEVICE
workspace/env/python/bin/python tools/provision.py summary --port PORT
workspace/env/python/bin/python tools/provision.py storage-root --port PORT --device-id DEVICE --confirm-irreversible ESP32-S3
workspace/env/python/bin/python tools/provision.py ds-root --port PORT --device-id DEVICE --confirm-irreversible ESP32-S3
workspace/env/python/bin/python tools/provision.py flash-key --port PORT --device-id DEVICE --confirm-irreversible ESP32-S3
workspace/env/python/bin/python tools/provision.py summary --port PORT
```

The three programming commands retain Espressif's interactive confirmation. They read the prepared files and reject missing, malformed or publicly accessible secrets. `flash-key` submits both 32-byte halves in one invocation with explicit purposes and blocks. An interrupted eFuse operation still requires inspection; inspect the affected blocks before retrying.

Program KEY0 with HMAC_UP for storage and KEY1 with HMAC_DOWN_DIGITAL_SIGNATURE for DS before first secured boot. Confirm their purposes and protection. DS RSA parameters are a separate encrypted identity object; programming the root does not install one.

Program KEY2 as XTS_AES_256_KEY_1 and KEY3 as XTS_AES_256_KEY_2 before first secured boot. Build verification requires both RSA signatures on bootloader and application. After checking the protected roots, the bootloader permanently disables USB Serial/JTAG and USB OTG ROM download while retaining secure UART. First boot uses those two signatures to establish the current/standby digests in KEY4/KEY5 and revokes the unused third slot. Inspect eFuse state and confirm secure UART recovery.

## Validation records

Retain the device ID, chip revision, image hashes, eFuse summary and results of the acceptance checks in the private workspace. Native and emulated test coverage is described in [testing](testing.md). Security assumptions and physical attack limits are defined in [security](../SECURITY.md).
