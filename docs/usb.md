# USB transports

The USB device exposes two interfaces: CTAPHID and USB CCID, on native ESP32-S3 OTG. HID uses 64-byte reports on endpoints 0x01/0x81. CCID uses bulk endpoints 0x02/0x82, a single permanently present virtual card and extended APDU exchange. VID/PID are `0xcafe:0x2876`, defined in `source/usb_ids.h`.

## CTAPHID

| HID command | Behavior |
| --- | --- |
| INIT | Allocate/resynchronize a channel; reports CBOR and WINK capabilities |
| PING | Echo, including fragmented maximum-length requests |
| CBOR | CTAP2 commands |
| MSG | CTAP1/U2F APDUs |
| CANCEL | Cancel the active CBOR or Vault request before its commit point |
| WINK | Blink the board LED for three seconds |
| KEEPALIVE | PROCESSING or UPNEEDED during a running request |
| Vendor 0x40 | Owner-authorized application OTA and health diagnostics |
| Vendor 0x41 | Password-vault session, authentication and record commands |

HID messages are limited to 4096 bytes; USB reports remain 64 bytes.

## Vault

Vendor command `0x41` carries an operation byte, a slot byte and operation data. Responses start with a two-byte status (`9000` on success). Vault sessions use their own master-password authentication and are bound to the HID channel. Vault record access uses HID; backups also access OATH over CCID (PC/SC on Linux).

| Operation | Data |
| --- | --- |
| `00` | Open a session and return vault information |
| `01` | Read vault information |
| `02` | Close the session and clear its secrets |
| `03` | Revoke the RAM authorization token using HMAC-SHA256(token, `revoke`) |
| `04` | `DE AD`; erase the vault after a five-second device hold |
| `10` | Install the encrypted master-password configuration |
| `11` | Client ephemeral public key and encrypted password-derived credential |
| `12` | Client ephemeral public key and encrypted authorization proof |
| `20` / `21` / `22` | Read / write / delete a record in the selected slot |
| `23` | Replace the encrypted master-password configuration |
| `25` | Read only the encrypted metadata section |
| `26` | Read the authenticated 16-byte storage revision (slot zero, no request data) |

Vault information contains 62 bytes of metadata, a 32-byte ephemeral X25519 public key and a 32-byte single-use challenge. The transport key uses HKDF-SHA-256 with the challenge, both public keys and the HID channel. Setup and password verification use AES-256-GCM. Successful password verification returns the encrypted random data key and authorization token; subsequent sessions authenticate with a token-bound HMAC. Each password unlock and password change rotates the RAM-only token. Authenticated record commands carry a four-byte little-endian sequence counter and HMAC-SHA256 over the operation, slot, counter and data. Their response body contains a status, data and HMAC-SHA256 over `R`, the counter and the response status/data. The revision changes on successful record mutation, configuration replacement, vault erase or recovery after a storage failure; a reboot generates a fresh revision. The revision is held in RAM and persists across channel close. Clients compare the authenticated revision before using cached records and refresh it after each acknowledged mutation. Session and token inactivity expire after five minutes; tokens also expire after 24 hours. USB reset and channel resynchronization revoke authorization.

## CCID and APDUs

CCID accepts up to 8192 bytes of application data; CTAP messages are limited to 4096 bytes on both transports. Power-on returns a T=1 ATR. SELECT uses the following application identifiers:

| Application | AID |
| --- | --- |
| FIDO | `A0000006472F0001` |
| OpenPGP | `D27600012401` |
| PIV | `A000000308000010000100` |
| OATH | `A0000005272101` |

FIDO SELECT returns `U2F_V2`. CTAP2 uses `80 10 00 00`, with short/extended Lc, short command chaining through CLA 0x90 and Le-bounded response chaining through GET RESPONSE. Responses contain the CTAP status/data followed by ISO status 9000. U2F retains its own ISO status words. Unknown AIDs return 6A82. Application selection, power-off and USB reset clear application authorization.

CCID supports power/status, T=1 parameter retrieval, fixed parameter validation, class clock/rate queries, APDU transfer and abort. Time-extension responses keep the CCID request alive during processing and touch.

## Request ownership

Only one transport request owns authenticator state. A partial HID message or executing request makes CCID return slot busy; CCID execution makes other HID channels busy. A transport switch uses a distinct CTAP channel so assertion/management enumeration cannot continue across unrelated transports. Disconnect/suspend cancels pending authorization and resets sessions. USB callbacks only assemble input or set cancellation state; cryptographic requests run from the main loop.

Transport checks are described in [testing](testing.md) and [device validation](device-validation.md).

Vault records contain a two-byte big-endian metadata length, an AES-GCM metadata envelope and a separate AES-GCM secret envelope. Metadata authenticates the slot; secrets authenticate the slot and entry identifier. The 2048-byte record limit includes both envelopes.
