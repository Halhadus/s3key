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

CCID accepts up to 8192 bytes of application data. The CTAP message limit remains 2048 bytes on both transports. The CCID layer validates header lengths, slots, sequence numbers, activation, protocol parameters and malformed APDUs. Power-on returns a T=1 ATR. FIDO SELECT uses AID `A0000006472F0001` and returns `U2F_V2`, because CTAP1 and CTAP2 are both implemented. CTAP2 uses `80 10 00 00`, supporting short and extended Lc and short command chaining with CLA 0x90, and Le-bounded response chaining through GET RESPONSE. A CTAP response is followed by ISO status 9000; the first data byte remains the CTAP status. U2F retains its own ISO status words. OpenPGP selects `D27600012401`, PIV selects `A000000308000010000100`, and OATH selects `A0000005272101`. Unknown AIDs return 6A82. Application selection, power-off and USB reset clear application authorization.

CCID supports power/status, T=1 parameter retrieval, fixed parameter validation, class clock/rate queries, APDU transfer and abort. Time-extension responses keep the CCID request alive during processing and touch.

## Request ownership

Only one transport request owns authenticator state. A partial HID message or executing request makes CCID return slot busy; CCID execution makes other HID channels busy. A transport switch uses a distinct CTAP channel so assertion/management enumeration cannot continue across unrelated transports. Disconnect/suspend cancels pending authorization and resets sessions. USB callbacks only assemble input or set cancellation state; cryptographic requests run from the main loop.

## Testing

Offline tests exercise framing, selection, maximum messages, malformed input, command chaining, abort and time extensions. Enumeration, PC/SC driver compatibility, endpoint/DMA behavior and simultaneous host access require hardware tests.
