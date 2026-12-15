# Smart-card applications

OpenPGP, PIV and OATH run over CCID. Each application has separate credentials, authorization and reset state. Application selection and USB/card reset clear session authorization. FIDO reset does not erase these applications.

The host CLI uses `libpcsclite` and the running PC/SC service. On Arch Linux, install `pcsclite ccid`; on Debian/Ubuntu, install `pcscd libccid`. Enable the PC/SC service/socket and select the S3Key reader. The firmware provides one card slot with multiple application AIDs. Register VID/PID `cafe:2876` in the installed libccid driver if its device list does not contain S3Key. Prepare an updated plist with:

```sh
workspace/env/python/bin/python tools/pcsc.py --plist /path/to/ifd-ccid.bundle/Contents/Info.plist
```

The output is `workspace/packages/Info.plist`. Back up the installed plist, install this file in its place, restart PC/SC and reconnect the device. Distribution updates can replace the driver plist.

```sh
./s3key openpgp info
./s3key piv info
./s3key oath info
```

Use `--reader READER_NAME` after the application name to select an exact reader.

## OpenPGP

The application uses AID `D27600012401` and OpenPGP card version 3.4. It provides signature, decipherment and authentication keys, cardholder data, fingerprints, creation dates, three certificate instances and private-use data objects.

| Facility | Behavior |
| --- | --- |
| PW1 | Default `123456`; signature and general-use verification states are distinct |
| PW3 | Default `12345678`; administration and key installation |
| Retry limits | Three attempts by default; configurable 1–255 attempts for PW1/PW3/resetting code |
| PIN changes | VERIFY, CHANGE REFERENCE DATA and RESET RETRY COUNTER |
| RSA | 2048/3072/4096; generation, import, PKCS#1 v1.5 signing/decipherment |
| ECDSA/ECDH | P-256, secp256k1, P-384, P-521 and Brainpool P256/P384/P512 |
| Ed25519 / X25519 | Signing / key agreement |
| Algorithm selection | Independent attributes per key; changing attributes invalidates an incompatible installed key |
| Signature counter | Three-byte persistent counter; new signature-key installation resets it |
| Touch | Per-key UIF; enabled/permanent policies require fresh presence |
| AES | Imported AES-128/192/256 key for CBC encipher/decipher |
| KDF | Host-derived SHA-256 iterated/salted PIN format; KDF DO and verifier installation are atomic |
| Certificates | AUT, DEC and SIG instances selected with SELECT DATA |
| Attestation | Replaceable RSA/ECDSA issuer, local certificate and statements for generated keys |
| Lifecycle | TERMINATE with PW3 authority or blocked PW3; ACTIVATE resets a terminated application |

Use a standard OpenPGP card client such as GnuPG for key management:

```sh
gpg --card-status
gpg --card-edit
```

Change default PINs before generating/importing keys. Signature authorization is single-use by default; PW status can enable repeated signatures. UIF value 2 cannot be disabled without resetting OpenPGP. Private key export is unavailable.

Private-use data objects have separate read/write conditions:

| Object | Read | Write |
| --- | --- | --- |
| 0101 | Public | PW1 general-use verification |
| 0102 | Public | PW3 |
| 0103 | PW1 general-use verification | PW1 general-use verification |
| 0104 | PW3 | PW3 |

## PIV

For host compatibility, S3Key advertises a YubiKey 5.7.4-compatible PIV profile via the CCID ATR and PIV GET VERSION response. Compatible with Yubico PIV Tool.

AID `A000000308000010000100` provides PIN/PUK verification, management-key authentication, asymmetric key slots, certificate/data objects and GENERAL AUTHENTICATE.

| Facility | Behavior |
| --- | --- |
| PIN / PUK | Defaults `123456` / `12345678`; three persistent attempts each |
| Management key | Default 24-byte `0102030405060708` repeated three times |
| Management algorithms | 3DES, AES-128, AES-192, AES-256; single/mutual challenge-response |
| Key slots | 9A, 9C, 9D, 9E and retired slots 82–95 |
| RSA | 1024/2048/3072/4096 generation/import and raw private operations |
| ECC | P-256/P-384 generation/import, ECDSA and ECDH |
| Curve25519 | Ed25519 signing and X25519 agreement |
| PIN policy | Never, once per session, or always; defaults depend on slot |
| Touch policy | Never, fresh presence, or 15-second per-slot cache |
| Data objects | Certificates, CHUID, CCC and card metadata; protected objects require PIN |
| Key administration | Generate/import, metadata, atomic move and delete |
| Attestation | Locally issued certificate for an on-device-generated key; F9 holds the issuer |
| Reset | PIN and PUK must both be blocked; fresh five-second hold clears PIV |

Change the PIN, PUK and management key before installing keys. Setting new retry limits resets PIN/PUK to their default values. A failed always-PIN operation consumes its verification state.

Generate a key with the project CLI; the management key is requested interactively:

```sh
./s3key piv generate 9c --algorithm p256 --pin-policy always --touch --output workspace/packages/piv-9c-public.pem
```

Standard PIV clients can manage objects and certificates over PC/SC. PIV reset, key moves and certificate writes do not modify OpenPGP, OATH or FIDO state.

## OATH

AID `A0000005272101` supports HOTP and TOTP with HMAC-SHA-1/SHA-256/SHA-512 and 6–8 digits. Up to 64 credentials are indexed, subject to shared object-storage capacity. Names are at most 64 bytes and secrets at most 128 bytes. TOTP receives the time-step challenge from the host; the CLI uses a 30-second period.

```sh
./s3key oath add account --type totp --algorithm sha256 --digits 6 --touch
./s3key oath list
./s3key oath calculate account
./s3key oath delete account
./s3key oath password
```

Adding a credential requests its Base32 secret interactively. HOTP accepts `--counter` for its initial counter. Password authentication uses the application ID as the PBKDF2 salt and mutual HMAC challenge-response. Passwords and OTP secrets are not command-line arguments.

HOTP increments its persistent counter before returning a code. A lost response or power interruption can skip a value; an uncommitted value is not returned. Touch-required credentials are listed by CALCULATE ALL without generating a code. The only-increasing property rejects repeated or decreasing TOTP challenges.

OATH backup uses two S3Key-specific APDUs: INS `06` reads a page (`00` or `01`, 32 slots each), after OATH authorization and a fresh physical touch for a nonempty page. The reply contains repeated `71` TLVs. INS `07` restores one record, rejecting existing names rather than overwriting. Each portable record is `name_len | key_len | type_algorithm | digits | properties | counter[8] | last[8] | name | key`, with byte lengths and big-endian counters. OATH secrets are exportable through these authorized commands; use a trusted local host. The client includes these records only in the encrypted `.s3vault` backup.

OATH reset clears all OATH credentials and access-code state after a fresh five-second hold:

```sh
./s3key oath reset
```

## Storage and APDU access

Application objects use the fixed 256 KiB partition and an independent sealed master. Two-bank compaction preserves the previous published state until the replacement is complete. Available live storage is one 128 KiB bank, with 192 indexed objects across the applications. Capacity depends on key sizes and certificate lengths. OpenPGP values are at most 8192 bytes; PIV object values reserve space for their response envelope.

The CLI exposes raw application APDUs for commands without a dedicated subcommand. Supply a four-byte CLA=00 header and an optional binary input file. The tool handles command chaining and GET RESPONSE and returns an error for a non-success status:

```sh
./s3key openpgp apdu 00ca004f
./s3key piv apdu 00f7009c
```

APDU input may contain private material. Keep such files in a protected workspace and remove them when no longer needed.

## DS RSA identities

Prepare and import device-bound RSA identities as described in [crypto services](crypto.md#digital-signature-objects). APDU `F3` accepts TLV tags `90` (1604-byte encrypted parameters), `91` (big-endian modulus) and `92` (public exponent).

| Application | P1 / P2 | Authorization / policy |
| --- | --- | --- |
| OpenPGP | Slot 1–4 / 0 | PW3; optional `AB` sets UIF to 0/1/2; permanent touch requirements are retained |
| PIV | 0 / key slot | Management authentication; `AA`/`AB` set PIN/touch policy |
