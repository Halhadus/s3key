# S3Key

S3Key is USB security-key firmware for ESP32-S3FH4R2, with FIDO2/U2F, OpenPGP, PIV and OATH applications. It supports passkeys, PIN verification, credential management, encrypted credential archives and owner-signed firmware updates. The application is written in C and uses ESP-IDF and TinyUSB.

The device exposes FIDO over USB HID and CCID, and OpenPGP/PIV/OATH over CCID. A GPIO button supplies user presence, and a client-entered PIN supplies user verification. Wi-Fi, Bluetooth, network services, TLS, CDC, mass storage and debug consoles are disabled.

## Getting started

Linux, Python 3.11+, Git, CMake, Ninja, a C compiler and OpenSSL development headers are required. Prepare the workspace and run the native tests:

```sh
python3 tools/setup_workspace.py --offline
workspace/env/python/bin/python tests/run.py
```

For target builds, install the pinned SDK and create the workspace signing keys:

```sh
python3 tools/setup_workspace.py
workspace/env/python/bin/python tools/keys.py
workspace/env/python/bin/python tools/build.py
```

Secure Boot, release Flash Encryption and protected storage are required for operation. Secure UART Download remains available for recovery. See [installation](docs/installation.md) and [security](SECURITY.md) before installing an image.

[Espressif QEMU](docs/emulation.md) runs the signed firmware with persistent virtual Flash and eFuses for boot, crypto, storage and OTA tests.

## Protocols and credentials

| Capability | Implementation / limit |
| --- | --- |
| FIDO2 / WebAuthn | MakeCredential, GetAssertion and GetNextAssertion |
| CTAP versions | FIDO_2_0, FIDO_2_1 and FIDO_2_3; optional capabilities reported individually by GetInfo |
| CTAP1 / U2F | Version, registration, authentication and check-only requests |
| USB HID | INIT, PING, CBOR, MSG, CANCEL, WINK and KEEPALIVE; 2048-byte messages |
| USB CCID | FIDO, OpenPGP, PIV and OATH selection; short/extended APDUs, command/response chaining, abort and time extension |
| OpenPGP Card | Signature/decipher/authentication keys, PIN management, certificates, KDF and local attestation |
| PIV | Standard and retired key slots, management authentication, certificates, PIN/touch policy and local attestation |
| OATH | HOTP/TOTP, SHA-1/256/512, 6–8 digits, password authentication and touch |
| Credential algorithms | ES256 (`-7`), Ed25519 (`-8`) and ES384 (`-35`) |
| Resident credentials | Up to 1024 slots; available capacity also depends on metadata and imported ID lengths |
| Nonresident credentials | RP-bound 64-byte authenticated handles; registration consumes no resident slot |
| Metadata | RP IDs up to 253 bytes; RP/user/display names and user IDs up to 64 bytes |
| Credential lists | Up to 32 allow/exclude descriptors; imported resident IDs up to 1023 bytes |
| Credential management | RP/credential enumeration, deletion and user-info updates |
| Signature counters | Persistent leased counters for device-bound credentials; zero for backup-eligible credentials |
| Attestation | Packed self-attestation or `none`; local U2F and signing-key certificates |
| Archives | PIN-authorized export/import of eligible resident credentials, preserving IDs, keys and extension secrets |

## PIN, presence and extensions

| Capability | Implementation / limit |
| --- | --- |
| Presence | Fresh GPIO release/press with debounce; BOOT/GPIO0 by default |
| Authenticator selection | Physical presence confirmation |
| Reset | Request in the first ten seconds after power-up, followed by a fresh five-second button hold |
| PIN protocols | Protocols 1/2, retries, token permissions and RP binding |
| PIN policy | AlwaysUV, minimum length, force-change and optional complexity policy; maximum 63 UTF-8 bytes |
| Read-only management | Persistent `pcmr` tokens, encrypted device identifier and credential-store state |
| `credProtect` / `credBlob` | Protection levels 1/2/3; up to 64 bytes of credential blob data |
| HMAC / PRF | `hmac-secret` and `hmac-secret-mc`; WebAuthn PRF integration is provided by the client |
| Large Blobs | `largeBlobKey`; 32768-byte serialized array with fragmented writes and atomic bank replacement |
| Payments | `thirdPartyPayment` credential flag and assertion/management output; payment UI belongs to the client |
| `previewSign` / ARKG | Built-in signing extension using the version-4 draft wire format; see [signing](docs/signing.md) |
| Status | RGB indication and three-second WINK |

## Storage, crypto and firmware security

The fixed 4 MiB Flash layout contains two 1280 KiB application slots, a 1088 KiB credential journal, two 32 KiB Large Blob banks and a 256 KiB encrypted object partition. See [architecture](docs/architecture.md).

AES-128/256, SHA and supported MPI operations use ESP-IDF hardware backends. Curve arithmetic uses software implementations with applicable MPI/hash acceleration. The local crypto API includes RSA, seven Weierstrass curves, Ed25519, X25519, symmetric modes, HMAC and KDFs. OpenPGP/PIV/OATH use these services through their own PIN, management and presence policies; see [smart-card applications](docs/smartcard-applications.md).

The boot chain uses Secure Boot V2, XTS-AES-256 Flash/PSRAM encryption, eFuse HMAC, memory/stack protection and debug lockdown. Signed A/B application updates preserve credential state and permit trusted older releases. Initial provisioning permanently establishes device roots and current/standby signing digests; bootloader recovery remains available over secure UART.

[Device validation](docs/device-validation.md) covers USB interoperability, provisioning and recovery checks.

## Documentation

- [Installation](docs/installation.md), [usage](docs/usage.md), [hardware](docs/hardware.md) and [workspace](docs/workspace.md).
- [Architecture](docs/architecture.md), [USB transports](docs/usb.md), [capabilities](docs/capabilities.md), [smart-card applications](docs/smartcard-applications.md).
- [Crypto services](docs/crypto.md), [signing](docs/signing.md), [PIN policy](docs/pin-policy.md) and [archive format](docs/archive-format.md).
- [Updates](docs/updates.md), [recovery](docs/recovery.md), [security](SECURITY.md) and [device validation](docs/device-validation.md).
- [Development](docs/development.md), [testing](docs/testing.md), [contributing](CONTRIBUTING.md) and [sources/licenses](SOURCES.md).

GPL-3.0-or-later. Third-party components retain their license and copyright notices.
