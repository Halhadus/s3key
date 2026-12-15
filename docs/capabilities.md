# Capabilities

GetInfo reports the authenticator's implemented protocol capabilities.

## Protocols and credentials

| Capability | Interface / behavior | Limit |
| --- | --- | --- |
| CTAP2 | MakeCredential, GetAssertion, GetNextAssertion, GetInfo, ClientPIN, reset, selection, management, configuration and Large Blobs | 2048-byte messages |
| Version discovery | FIDO_2_0, FIDO_2_1, FIDO_2_3; U2F visibility follows AlwaysUV policy | Optional features reported individually |
| CTAP1/U2F | Registration, authentication, check-only and version | ES256 credentials |
| HID | Channels, fragmentation, INIT resynchronization, PING, CBOR, MSG, CANCEL, KEEPALIVE and WINK | 64-byte reports |
| CCID | FIDO/OpenPGP/PIV/OATH AIDs, short/extended APDUs, chaining, activation/status, abort and time extension | One slot, 8192-byte application data |
| Credential algorithms | ES256, Ed25519 and ES384 | COSE -7, -8 and -35 |
| Resident storage | Shared RP metadata and variable-length records | 512 slots, including maximum-size imported records |
| Nonresident handles | RP-bound authenticated native IDs | 64 bytes; no resident slot |
| Imported IDs | Resident archive credentials | 1..1023 bytes |
| RP/user data | RP ID, RP/user/display names and user handle | RP ID 253 bytes; other fields 64 bytes |
| Lists | Allow/exclude credential descriptors | 32 entries |
| Account discovery | RP-scoped resident enumeration, credential protection and UV filtering | Continuations expire |
| Management | Metadata, RP/credential enumeration, deletion and user-info update | PIN-token authorization |
| Attestation | Packed self-attestation, `none`, local certificate paths | Local certificates |

## Authorization and extensions

| Capability | Behavior / limit |
| --- | --- |
| UP | Fresh release followed by button press or capacitive touch, 25 ms debounce |
| UV | Client-entered PIN; protocols 1 and 2 |
| PIN retries | Eight persistent attempts; three consecutive failures trigger power-session blocking |
| PIN length | Default minimum four Unicode code points; maximum 63 UTF-8 bytes |
| PIN configuration | Minimum length, force-change, complexity policy and AlwaysUV |
| RP policy disclosure | Up to eight configured RP hashes |
| Tokens | Permission-scoped, time-limited, optional RP binding |
| PPUAT / `pcmr` | Persistent read-only management tokens |
| `encIdentifier` / `encCredStoreState` | Encrypted metadata for authorized read-only management |
| `credProtect` | Levels 1, 2 and 3 |
| `credBlob` | Up to 64 bytes |
| `hmac-secret` / `hmac-secret-mc` | One/two salts; separate UV/non-UV secret handling |
| WebAuthn PRF | Firmware HMAC primitives; client performs extension translation |
| `largeBlobKey` / Large Blobs | Per-credential key; 32768-byte serialized array |
| `thirdPartyPayment` | Credential flag plus assertion and management output |
| `previewSign` / ARKG | Built-in version-4 draft wire format; ARKG-P256 with 32-byte digest signing |
| Reset | USB; initial ten-second request window; fresh five-second hold |
| Vendor discovery | Native archive/configuration identifiers and supported subcommands |

## Crypto and platform security

The [crypto API](crypto.md) provides AES-128/192/256 modes, CMAC, GCM/CCM paths, SHA family and SHA-512/t, HMAC, HKDF, PBKDF2, 3DES, RSA, the Weierstrass curve set, Ed25519, X25519 and DS integration. Hardware use is documented per primitive. USB handlers enforce the authorization rules of FIDO, archive, owner-update and [smart-card applications](smartcard-applications.md).

| Facility | Required behavior |
| --- | --- |
| Owner manifest and ESP image verification | Checked before selecting an application update |
| ROM-rooted Secure Boot | Secure Boot V2, current and standby signing digests |
| Flash/PSRAM encryption | XTS-AES-256 release policy |
| Storage master | KEY0 HMAC-sealed master |
| DS root | KEY1 downstream HMAC purpose and protection |
| Prepared XTS key | KEY2/KEY3 purposes and protection checked before first security transition |
| Debug | USB/pad JTAG disabled |
| UART recovery | Secure Download retained; signed/pre-encrypted bootloader/application replacement |
| ROM USB download | USB Serial/JTAG and USB OTG download permanently disabled |
| Application updates | Signed A/B OTA; trusted older versions allowed |

Security requirements are specified in [security](../SECURITY.md).
