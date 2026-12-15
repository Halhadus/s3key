# S3Key

S3Key is USB security-key firmware for ESP32-S3FH4R2, with FIDO2/U2F, OpenPGP, PIV, OATH and password-vault applications. It supports passkeys, PIN verification, credential management, encrypted credential archives and owner-signed firmware updates. The application is written in C, with local ESP32-S3 runtime, bootloader and USB implementations.

The device exposes FIDO over USB HID and CCID, and OpenPGP/PIV/OATH over CCID. A GPIO button or [capacitive touch input](docs/capacitive-touch.md) supplies user presence, and a client-entered PIN supplies user verification. Wi-Fi, Bluetooth, network services, TLS, CDC, mass storage and debug consoles are disabled.

`./s3key gui` opens the [desktop manager](docs/usage.md#graphical-manager) for logins, passkeys, one-time passwords and card applications.

## Getting started

Install the [host dependencies](docs/installation.md#host-tools), then prepare the toolchain, signing keys and firmware:

```sh
python3 tools/setup_workspace.py
workspace/env/python/bin/python tools/keys.py
workspace/env/python/bin/python tools/build.py
```

Secure Boot, release Flash Encryption and protected storage are required for operation. Secure UART Download remains available for recovery. See [installation](docs/installation.md) and [security](SECURITY.md) before installing an image.

Development checks are described in [testing](docs/testing.md); target emulation is described in [emulation](docs/emulation.md).

## Protocols and credentials

| Capability | Implementation / limit |
| --- | --- |
| FIDO2 / WebAuthn | CTAP 2.0, 2.1 and 2.3; optional capabilities reported by GetInfo |
| CTAP1 / U2F | Registration, authentication and check-only requests |
| USB | HID and CCID; one smart-card slot with multiple application AIDs |
| OpenPGP Card | Signature/decipher/authentication keys, PIN management, certificates, KDF and local attestation |
| PIV | Standard and retired key slots, management authentication, certificates, PIN/touch policy and local attestation |
| OATH | HOTP/TOTP, SHA-1/256/512, 6–8 digits, password authentication and touch |
| Password vault | 256 encrypted login/folder entries, independent master password and backup |
| Credential algorithms | ES256 (`-7`), Ed25519 (`-8`) and ES384 (`-35`) |
| Resident credentials | 512 resident credentials, including maximum-size imported records |
| Nonresident credentials | RP-bound 64-byte authenticated handles; registration consumes no resident slot |
| Credential management | RP/credential enumeration, deletion and user-info updates |
| Attestation | Packed self-attestation or `none`; local U2F and signing-key certificates |
| Archives | PIN-authorized export/import of eligible resident credentials, preserving IDs, keys and extension secrets |

## PIN, presence and extensions

PIN/UV protocols 1 and 2 provide permission-scoped tokens, RP binding, retry limits and configurable PIN policy. Presence requires released inputs followed by a fresh press or touch. See [PIN policy](docs/pin-policy.md) for verification and reset rules.

Extensions include `credProtect`, `credBlob`, `hmac-secret`, `hmac-secret-mc`, Large Blobs, encrypted management metadata, `thirdPartyPayment` and [preview signing](docs/signing.md). The [capability reference](docs/capabilities.md) lists limits and interfaces.

## Storage, crypto and firmware security

The fixed 4 MiB [Flash layout](docs/architecture.md#flash-layout) provides A/B application slots and separate FIDO, password-vault and smart-card storage.

AES-128/256, SHA and supported MPI operations use local hardware backends. Curve arithmetic uses software implementations with applicable MPI/hash acceleration. The local crypto API includes RSA, seven Weierstrass curves, Ed25519, X25519, symmetric modes, HMAC and KDFs. OpenPGP/PIV/OATH use these services through their own PIN, management and presence policies; see [smart-card applications](docs/smartcard-applications.md).

The boot chain uses Secure Boot V2, XTS-AES-256 Flash/PSRAM encryption, eFuse HMAC, memory/stack protection and debug lockdown. Signed A/B application updates preserve credential state and permit trusted older releases. Initial provisioning permanently establishes device roots and current/standby signing digests; bootloader recovery remains available over secure UART.

## Documentation

- [Installation](docs/installation.md), [usage](docs/usage.md), [hardware](docs/hardware.md) and [workspace](docs/workspace.md).
- [Power management](docs/power-management.md), temperature monitoring and USB suspend behavior.
- [Architecture](docs/architecture.md), [USB transports](docs/usb.md), [capabilities](docs/capabilities.md), [smart-card applications](docs/smartcard-applications.md).
- [Crypto services](docs/crypto.md), [signing](docs/signing.md), [PIN policy](docs/pin-policy.md) and [archive format](docs/archive-format.md).
- [Updates](docs/updates.md), [recovery](docs/recovery.md), [security](SECURITY.md) and [device validation](docs/device-validation.md).
- [Development](docs/development.md), [testing](docs/testing.md), [contributing](CONTRIBUTING.md) and [sources/licenses](SOURCES.md).

GPL-3.0-or-later. Third-party components retain their license and copyright notices.
