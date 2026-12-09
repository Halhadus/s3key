# FIDO PIN and user-presence policy

## Presence and verification

A fresh BOOT press or capacitive touch supplies user presence (UP); a successful client-entered PIN supplies user verification (UV). Both presence inputs must first be released. PIN/UV protocols 1 and 2 are supported. Protocol 2 separates HMAC and AES keys through HKDF and uses a fresh AES-CBC IV. The default minimum PIN length is four Unicode code points, with at most 63 encoded UTF-8 bytes. Invalid UTF-8, malformed padding and embedded data after the PIN terminator are rejected.

## Retries and tokens

The device maintains eight persistent PIN retries. Three consecutive failures in one power session block PIN authentication until a power cycle. Successful verification restores retries. A changed PIN, forced policy change, authenticator reset or invalid token context removes the relevant authorization. Ordinary tokens are permission-scoped and optionally RP-bound. They expire after ten minutes, or after 30 seconds without initial use. Assertion/management continuation state has its own deadlines. MakeCredential/GetAssertion bind and consume presence-related permissions according to the implemented CTAP rules. Persistent read-only credential-management tokens grant metadata access only.

## Policy configuration

AlwaysUV requires PIN authorization for operations covered by that policy. It can be disabled without a PIN token when no PIN is enrolled. Enabling complexity policy is one-way until reset. Complexity rejects repeated characters and simple increasing/decreasing Unicode sequences. A policy change may force a new PIN; choosing the old PIN again does not satisfy forced change.

The `minPinLength` and `pinComplexityPolicy` extension outputs are restricted to configured RP hashes; at most eight are retained. GetInfo reports the authenticator's PIN policy. PIN configuration and credential management use authenticated request transcripts and token permissions. `enableLongTouchForReset` succeeds idempotently; long touch is enabled by default and cannot be disabled through configuration.

## Reset

Reset must be requested in the first ten seconds after power-up. It requires a fresh release, then a continuous five-second hold. It removes PIN, resident and nonresident credential validity, portable-archive policy and preview signing capability. It does not reset hardware eFuses, Flash Encryption keys or Secure Boot trust.
