# Using S3Key

## Graphical manager

The Flutter client manages logins, folders, passkeys, OATH accounts, OpenPGP and PIV. Build and launch it with:

```sh
python3 tools/client.py linux
./s3key gui
```

The client requires PC/SC for card applications. Passwords use a separate vault master password. Device PINs and OATH authentication are requested by their respective operations. See [client](client.md) for Android, packaging and Firefox integration.

## Identify the device

The CLI selects HID VID/PID `cafe:2876`. Close clients holding the key if they prevent access, then inspect it:

```sh
./s3key health
./s3key info
```

`health` reports boot/fault state, runtime security flags (including `usb_rom_download_disabled`), PSRAM/internal-memory capacity, credential-store usage and application password/default status. `application_security` distinguishes factory defaults, changed PINs, configured passwords and unknown status. OpenPGP KDF-managed PINs report unknown. `info` returns CTAP GetInfo capabilities. For multiple devices, put `--path /dev/hidrawN` before the command. USB and PC/SC details are in [USB transports](usb.md).

## PIN and passkeys

Set or change the standard CTAP PIN:

```sh
./s3key set-pin
./s3key change-pin
```

The default minimum is four Unicode code points, and the maximum is 63 UTF-8 bytes. Retry and token rules are in [PIN policy](pin-policy.md).

Register S3Key through a relying party's security-key or passkey settings. Press the configured presence button or touch the capacitive pad when requested; release both inputs first. An input already held is not approval. A PIN provides UV when the client or policy requires it. Resident credentials support account discovery; nonresident credentials require the relying party to retain the credential ID. Supported credential algorithms are ES256, Ed25519 and ES384.

LED states are listed in [hardware](hardware.md#button-and-led-behavior).

## Credential management and policy

```sh
./s3key credentials
./s3key always-uv on
./s3key minimum-pin 6
```

Credential enumeration and configuration request a PIN with the appropriate permission. `delete` accepts the selected credential's hexadecimal ID:

```sh
./s3key delete CREDENTIAL_ID_HEX
```

AlwaysUV applies the configured verification requirement, including its U2F restrictions. Raising the minimum or enabling complexity may require a PIN change. Persistent read-only management tokens support enumeration and encrypted identifier/store-state metadata; they do not authorize signing or mutation.

## SSH and disk unlock

OpenSSH FIDO support uses `ed25519-sk` or `ecdsa-sk`. A resident credential requiring PIN verification can be created with:

```sh
ssh-keygen -t ed25519-sk -O resident -O verify-required -f "$HOME/.ssh/id_s3key_sk"
```

Install the generated public key on the server. The local key file holds the authenticator reference; resident references can be retrieved with `ssh-keygen -K`. Client/server FIDO support and server verification policy are configured in OpenSSH; see the [ssh-keygen manual](https://man.openbsd.org/ssh-keygen).

FIDO2 disk-unlock clients can derive an unlocking secret through `hmac-secret`. LUKS2 enrollment and boot-time use depend on `systemd-cryptenroll`, the distribution's initramfs and its FIDO2 policy. Verify enrollment and the intended boot environment before depending on the key for disk access; see [systemd-cryptenroll](https://www.freedesktop.org/software/systemd/man/latest/systemd-cryptenroll.html).

## Encrypted credential archives

With a CTAP PIN configured, inspect and set archive policy:

```sh
./s3key archive info
./s3key archive policy --exportable on
./s3key archive export --output workspace/backups/passkeys.s3ka
./s3key archive import --input workspace/backups/passkeys.s3ka
```

Export policy applies to newly created resident credentials. Existing device-bound credentials keep their policy. Use `--exportable off` for subsequent device-bound creation. Nonresident and nonexportable credentials are not enumerated for export.

Archives preserve credential IDs, private keys, RP/user metadata, HMAC secrets and Large Blob keys. Imports validate complete records and publish atomically. Restoring the global Large Blob array requires an empty destination. Eligible preview-signing credentials also carry the secret from which their signing capability derives. Keep the encrypted archive and passphrase separately; decrypted JSON contains private material. See [archive format](archive-format.md).

## Signing, updates and reset

A compatible `previewSign` client creates a signing handle through MakeCredential and requests signatures through GetAssertion. [Signing](signing.md) defines the CBOR fields, ARKG derivation and UP/UV policy.

Use `./s3key update BUNDLE` for an owner-authorized application bundle; [updates](updates.md) describes signing and transfer. Bootloader replacement and physical recovery use the secure UART procedure in [recovery](recovery.md).

`./s3key reset` must be issued in the initial ten-second power-up window. Release the button, then hold it continuously for five seconds when requested. It invalidates FIDO credentials, the FIDO PIN and preview signing handles while preserving OpenPGP/PIV/OATH state and hardware/firmware trust. Re-enroll accounts or restore eligible archives afterward.

## Smart-card applications

OpenPGP, PIV and OATH use the CCID interface and a PC/SC service. Their PINs and keys are independent of the FIDO PIN. See [smart-card applications](smartcard-applications.md) for defaults, commands, supported algorithms and reset behavior.

```sh
./s3key openpgp info
./s3key piv info
./s3key oath list
```

Use `--reader READER_NAME` after the application name when several PC/SC readers are available.
