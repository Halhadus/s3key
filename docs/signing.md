# Preview signing

`previewSign` creates an ARKG signing handle through MakeCredential and signs client-provided digests through GetAssertion.

## Protocol compatibility

The extension uses the version-4 draft wire format with algorithm identifier `-65539` and public-seed identifier `-65700`. Clients must implement this encoding and derivation.

## Registration

Registration requests `previewSign: {3: [-65539], 4: flags}` within makeCredential extensions. Flags are 0 (unattended), 1 (UP required, default) or 5 (UP and UV required). Registration follows FIDO authorization. The response's signed authenticator data contains `{3: -65539}`; unsigned extension outputs contain `{7: attestationObjectBytes}`. The nested integer-keyed attestation object carries a separate signing-key handle and the ARKG public seed, containing P-256 blinding and KEM public keys. Save the credential ID, signing-key handle and complete public seed; these are different objects.

## Handle binding and authorization

The signing seed is derived from the credential secret, RP hash, a fresh auxiliary nonce and the policy in the authenticated handle. The handle has an independent HMAC binding to the credential and RP. Archive export of an eligible credential preserves its derived signing authority.

## Public derivation

A relying party can derive public keys offline with fresh 32-byte entropy and up to 64 context bytes. Each operation produces a P-256 public key and an 81-byte ARKG ticket (16-byte integrity tag plus uncompressed point). `fido2.cose.ARKG_P256_PLACEHOLDER.derive_public_key` provides an independent client implementation. It returns COSE_Sign_Args `{3: -65539, -1: ticket, -2: context}`.

## Signature requests

An assertion uses a nonempty allow list containing the associated credential and `previewSign: {2: signingHandle, 6: digest32, 7: encodedSignArgs}`. The payload is a 32-byte SHA-256 digest; the firmware does not add authenticatorData or hash that digest again for the preview signature. It verifies handle integrity, algorithm, ticket/context and the recorded UP/UV policy before returning a raw 64-byte R||S ECDSA signature in signed extension output `{6: signature}`. The ordinary assertion still signs authenticatorData || clientDataHash with the FIDO credential key.

## Attestation and credential lifecycle

The nested signing-key attestation is `none` when none was selected. Packed mode includes a local per-device self-signed certificate and ECDSA attestation. The outer credential uses the selected ordinary FIDO attestation format. Reset destroys the master secret and invalidates all generated signing handles. Archive import preserves the credential secret and RP, allowing eligible signing handles to remain usable.

References: [previewSign v4](https://yubicolabs.github.io/webauthn-sign-extension/4/), [ARKG draft-08](https://www.ietf.org/archive/id/draft-bradleylundberg-cfrg-arkg-08.html), RFC9380 and RFC5869.
