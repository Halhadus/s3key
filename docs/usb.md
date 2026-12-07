# USB transports

The USB device exposes two interfaces: CTAPHID and USB CCID, on native ESP32-S3 OTG. HID uses 64-byte reports on endpoints 0x01/0x81. CCID uses bulk endpoints 0x02/0x82, a single permanently present virtual card and extended APDU exchange. VID/PID are `0xcafe:0x2876`, defined in `firmware/usb_ids.h`.

## CTAPHID

| HID command | Behavior |
| --- | --- |
| INIT | Allocate/resynchronize a channel; reports CBOR and WINK capabilities |
| PING | Echo, including fragmented maximum-length requests |
| CBOR | CTAP2 commands |
| MSG | CTAP1/U2F APDUs |
| CANCEL | Cancel the active CBOR request before its commit point |
| WINK | Blink the board LED for three seconds |
| KEEPALIVE | PROCESSING or UPNEEDED during a running request |
| Vendor 0x40 | Owner-authorized application OTA and health diagnostics |

## CCID and APDUs

CCID accepts up to 8192 bytes of application data; CTAP messages are limited to 2048 bytes on both transports. Power-on returns a T=1 ATR. SELECT uses the following application identifiers:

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
