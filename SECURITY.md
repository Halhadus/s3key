# Security

ESP32-S3 ROM authenticates the RSA-PSS-3072 ESP-IDF bootloader, which authenticates the application. Secure Boot V2, XTS-AES-256 release encryption, protected HMAC/XTS roots and disabled USB/pad JTAG are required for application operation. Secure UART Download remains enabled for recovery.

## Provisioning and trust

| eFuse block | Purpose |
| --- | --- |
| KEY0 | Read/write-protected HMAC_UP storage root |
| KEY1 | Read/write-protected HMAC_DOWN_DIGITAL_SIGNATURE root |
| KEY2 / KEY3 | Read/write-protected XTS-AES-256 key halves |
| KEY4 / KEY5 | Write-protected current/standby RSA-3072 public-key digests |

`tools/keys.py` creates the ES256 update-owner key and two distinct RSA-3072 signing keys. Bootloader and application images carry both RSA signatures. First secured boot establishes both digests and revokes the unused third digest slot. Revocation is permanent; at least one trusted signer must remain unrevoked.

`tools/provision.py prepare --device-id DEVICE` creates per-device HMAC roots and a 64-byte XTS key. Back up that directory and the signing keys before programming. The programming commands reject missing, malformed or unprotected key files and retain Espressif's irreversible confirmation.

KEY0..KEY3 must be programmed before Secure Boot locks read-protection changes. The bootloader guard checks their purposes and read/write protection, then permanently disables ROM download through USB Serial/JTAG and USB OTG before the SDK security transition. The application repeats those checks and verifies encryption, debug/download policy and the fixed encrypted data partitions.

Root programming/protection, Secure Boot enable, signing-key revocation, encryption policy, debug disable and USB ROM download disable are one-way operations. Application anti-rollback is disabled; descriptor security version and manifest reserved word remain zero. Trusted older images are accepted, and routine updates do not write eFuses.

## Updates and recovery

The application verifies an ES256 owner manifest binding image length, SHA-256 digest and version. SDK image verification checks RSA signing trust before the inactive OTA slot is selected. Through HID, an owner-key replacement requires an image authorized by the installed owner and a trusted RSA signer.

Physical recovery accepts RSA-signed images encrypted with the device backup key; it does not use the application owner manifest. Bootloader replacement uses the signed, host-pre-encrypted [UART procedure](docs/recovery.md). It requires the device's XTS backup and an unrevoked signer. Secure Download permits ciphertext writes without operator authentication, so physical UART access can cause denial of service. The partition layout is fixed by [layout 1](docs/architecture.md#flash-layout).

## Runtime

The SAR entropy source feeds HMAC-DRBG-SHA-256. Repetition/population checks and reseeding failures block signing and key generation. KEY0-derived authenticated encryption seals the storage master. Crypto validation and buffer/register cleanup are specified in [crypto services](docs/crypto.md).

PIN tokens enforce permissions, lifetime and RP binding. Operations requiring presence need a fresh button release/press. Reset invalidates credential/PIN state while preserving hardware trust.

Credential handles and master sealing use authenticated encryption. Journal CRCs detect torn/corrupt writes; physical replay of mutable Flash state is not prevented. Attestation uses local keys and self-signed certificates. Preview-signing authority derived from an exportable credential is included in that credential's archive authority.

See [installation](docs/installation.md), [device validation](docs/device-validation.md), [updates](docs/updates.md) and [recovery](docs/recovery.md).

## Smart-card applications

OpenPGP PW1/PW3/reset-code verifiers, PIV PIN/PUK and management authority, and OATH access-code authentication are independent. Selecting another application or resetting USB clears session authority. Retry decrements are published before checking a PIN. Successful verification restores the configured limit. A PIN verifier consists of a random salt and SHA-256 digest and is stored inside the authenticated/encrypted object journal.

The application-object master uses a separate KEY0 HMAC domain from FIDO storage. AES-256-CCM protects private objects and metadata inside the Flash Encryption layer. HOTP counters are committed before a response is returned; interruption may skip a code. Application resets do not affect other namespaces. Mutable Flash replay is not prevented.

PIV ships with the standard default PIN/PUK and management key; OpenPGP ships with standard default PW1/PW3. Replace default authority before installing credentials. Key material is never exported through these application handlers. ECC and general RSA operations use private values in internal RAM and wipe owned temporaries; they are not isolated DS objects. PIV attestation certificates are issued by an on-device application authority.
