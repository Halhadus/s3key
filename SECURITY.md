# Security

ESP32-S3 ROM authenticates the RSA-PSS-3072 bootloader, which authenticates the application. Secure Boot V2, XTS-AES-256 release encryption, protected HMAC/XTS roots and disabled USB/pad JTAG are required for application operation. Secure UART Download remains enabled for recovery.

## Provisioning and trust

| eFuse block | Purpose |
| --- | --- |
| KEY0 | Read/write-protected HMAC_UP storage root |
| KEY1 | Read/write-protected HMAC_DOWN_DIGITAL_SIGNATURE root |
| KEY2 / KEY3 | Read/write-protected XTS-AES-256 key halves |
| KEY4 / KEY5 | Write-protected current/standby RSA-3072 public-key digests |

`tools/keys.py` creates the ES256 update-owner key and two distinct RSA-3072 signing keys as encrypted PKCS#8 files. Bootloader and application images carry both RSA signatures. First secured boot establishes both digests and revokes the unused third digest slot. Revocation is permanent; at least one trusted signer must remain unrevoked.

`tools/provision.py prepare --device-id DEVICE` creates per-device HMAC roots and a 64-byte XTS key. Back up that directory and the signing keys before programming. The programming commands reject missing, malformed or unprotected key files and retain Espressif's irreversible confirmation.

KEY0..KEY3 must be programmed before Secure Boot locks read-protection changes. The bootloader guard checks their purposes and read/write protection, then permanently disables ROM download through USB Serial/JTAG and USB OTG before first-boot provisioning. The application repeats those checks and verifies encryption, debug/download policy and the fixed encrypted data partitions.

Root programming/protection, Secure Boot enable, signing-key revocation, encryption policy, debug disable and USB ROM download disable are one-way operations. Application anti-rollback is disabled; descriptor security version and manifest reserved word remain zero. Trusted older images are accepted, and routine updates do not write eFuses.

## Updates and recovery

The application verifies an ES256 owner manifest binding image length, SHA-256 digest and version. The image verifier checks RSA signing trust through ROM before the inactive OTA slot is selected. Through HID, an owner-key replacement requires an image authorized by the installed owner and a trusted RSA signer.

Physical recovery accepts RSA-signed images encrypted with the device backup key; it does not use the application owner manifest. Bootloader replacement uses the signed, host-pre-encrypted [UART procedure](docs/recovery.md). It requires the device's XTS backup and an unrevoked signer. Secure Download permits ciphertext writes without operator authentication, so physical UART access can cause denial of service. The partition layout is fixed by [the partition map](docs/architecture.md#flash-layout).

## Runtime

Internal instruction/data permissions and external Flash/PSRAM permissions are checked and locked until reset. Application storage and PSRAM are non-executable, cached Flash writes are denied and a no-access stack guard is reserved. Peripheral PMS denies unused peripheral and World1 access; VECBASE is locked to the ROM vector table. Handlers run in World0 and share one address space.

The SAR entropy source feeds HMAC-DRBG-SHA-256. Repetition/population checks and reseeding failures block signing and key generation. KEY0-derived authenticated encryption seals the storage master. Crypto validation and buffer/register cleanup are specified in [crypto services](docs/crypto.md).

PIN tokens enforce permissions, lifetime and RP binding. Operations requiring presence need both inputs released followed by a fresh button press or capacitive touch. Reset invalidates credential/PIN state while preserving hardware trust.

Credential handles and master sealing use AES-256-CCM. FIDO journal records and sector headers carry device-bound HMAC-SHA-256 tags truncated to 128 bits. CRC and publication markers detect corruption and incomplete writes. Physical replay of a previously valid Flash snapshot is not prevented. Attestation uses local keys and self-signed certificates. Exportable credentials include their derived preview-signing authority.

## Smart-card applications

OpenPGP PW1/PW3/reset-code verifiers, PIV PIN/PUK and management authority, and OATH access-code authentication are independent. Selecting another application or resetting USB clears session authority. Retry decrements are published before checking a PIN; successful verification restores the configured limit. OpenPGP/PIV PIN verifiers use PBKDF2-HMAC-SHA-256 with 100000 iterations, a random 16-byte salt and a 32-byte output stored in the authenticated/encrypted object journal.

The application-object master uses a separate KEY0 HMAC domain from FIDO storage. AES-256-CCM protects private objects and metadata inside the Flash Encryption layer. HOTP counters are committed before a response is returned; interruption may skip a code. Application resets clear only their own namespace.

PIV ships with the standard default PIN/PUK and management key; OpenPGP ships with standard default PW1/PW3. Replace default authority before installing credentials. Key material is never exported through these application handlers. ECC and software-backed RSA operations use private values in internal RAM and wipe owned temporaries. Imported DS RSA identities keep encrypted parameters and use KEY1 downstream HMAC for private operations. PIV attestation certificates are issued by an on-device application authority.

## Password vault

The vault verifies its master password using a KEY0-bound HMAC-SHA-256 verifier and a persistent eight-attempt limit. The device generates a random data key and keeps the authorization token only in RAM. The data key is wrapped using a separate KEY0-bound password key; the configuration is stored in the independently sealed vault journal. Ephemeral X25519, HKDF-SHA-256 and AES-256-GCM protect authentication and key transfer against passive USB capture. Use a trusted USB connection; the key exchange does not authenticate the device.

The client retains the data key, authorization token and decrypted metadata while unlocked. Unlock and password changes rotate the authorization token. Device authorization expires after five minutes of inactivity or 24 hours, and USB reset clears it. Client locking revokes device authorization when the device is reachable. Password-encrypted backup files require a strong independent password. Passwords and notes use a separate encrypted record section and are decrypted on demand. Client inactivity, device disconnection and session locking clear local vault keys. The device also expires abandoned HID sessions. FIDO, OpenPGP, PIV and OATH authentication remain independent.
