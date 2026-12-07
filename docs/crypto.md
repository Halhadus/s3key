# Crypto services

`crypto_service.h` and `hardware_crypto.h` define the internal crypto API. USB access is mediated by FIDO, OpenPGP, PIV, OATH, archive and update handlers and their authorization policies.

## Algorithms and execution

| Primitive | Parameters | ESP32-S3 execution |
| --- | --- | --- |
| SHA | SHA-1, SHA-224/256/384/512 | SDK SHA engine |
| SHA-512 variants | SHA-512/224, SHA-512/256, byte-aligned SHA-512/t, 0 < t < 512, t != 384 | SDK extended SHA engine API |
| HMAC | SHA-1/224/256/384/512, application keys | SW HMAC composition over accelerated SHA |
| eFuse HMAC | HMAC-SHA-256, upstream/downstream key purposes | Dedicated peripheral; storage root uses KEY0 |
| HKDF / PBKDF2 | SHA family; bounded PBKDF2 iterations/output | SW KDF composition over accelerated SHA |
| AES-128/256 | ECB, CBC, CTR, CFB128, CFB8, OFB | HW AES blocks; mode handling in SW |
| AES-192 | Same six modes | Constant-time BearSSL SW blocks; S3 has no AES-192 accelerator |
| AES-CMAC | AES-128/192/256 | SW CMAC with HW blocks where available |
| AES-GCM | AES-128/256, 128-bit tags | SDK GCM; AES acceleration, GHASH according to SDK path |
| AES-CCM | AES-256, 128-bit tags | SDK CCM composition over accelerated AES |
| XTS-AES-256 | Flash/PSRAM protection | Dedicated memory-encryption engine under the required security policy |
| 3DES | Three-key CBC | SW |
| RSA | 1024/2048/3072/4096, generation/import, PKCS#1 v1.5/PSS signatures, PKCS#1 v1.5/OAEP encryption, blinded raw private operation with public verification | SW protocol/padding, HW MPI where supported |
| RSA Digital Signature | Encrypted parameter object; SHA-256 v1.5/PSS wrapper and encoded-message API | DS, eFuse downstream HMAC, AES, SHA, RSA engine |
| ECDSA / ECDH | secp256r1, secp256k1, secp384r1, secp521r1, brainpoolP256r1/P384r1/P512r1 | SW curve logic, SDK MPI acceleration where applicable |
| Ed25519 | PureEd25519 | SW Monocypher curve; SHA-512 routed through SDK HW backend |
| X25519 | RFC7748, low-order/all-zero shared secret rejected | SW Monocypher |
| ARKG-P256 | Preview signing seed, public/private derivation | SW construction; accelerated SHA and applicable MPI/ECDH paths |
| Random generation | HMAC-DRBG-SHA-256, periodic reseed | SAR entropy with RF disabled; HW random source and SHA |

AES and MPI use synchronous SDK polling paths under the peripheral locks. Hardware acceleration remains enabled.

## Linking

The local service entry points are retained in the target ELF and checked by build verification.

## Key validation and cleanup

RSA signing verifies each resulting signature before returning it. Ed25519 signing also verifies its result in addition to the duplicate-signature check. ECDSA signing verifies against the derived public key. Private-key validation and public-point checks precede ECDH. SHA backend errors latch the crypto fault; DRBG initialization/generation and metadata generation reject results produced during that fault. Contexts and owned temporary buffers are wiped. The transport completion path clears AES key registers, the four RSA operand memory banks and SHA state under the SDK peripheral locks, then scrubs unused task-stack space with a guard below the current stack pointer.

## Digital Signature objects

`tools/ds.py --key KEY.pem --root ROOT.bin --output workspace/keys/devices/DEVICE/identity.ds` prepares an encrypted `esp_ds_data_t` object for an RSA identity. ROOT must be that device's KEY1 HMAC root. DS performs private RSA exponentiation without exposing the decrypted parameters to application software; arbitrary RSA decryption still uses the MPI-backed software key path. See [security](../SECURITY.md) for key purposes and trust limitations.

## FIDO key representation

FIDO advertises ES256, Ed25519 and ES384. ES384 credentials retain a 32-byte random seed in the authenticated 64-byte handle: HKDF-SHA384 with `S3Key-ES384-seed-v1` expands 64 bytes, reduces modulo the P-384 order, and rejects zero. ES256/Ed25519 use their algorithm-specific private values in the same handle size. ES384 is identified by an authenticated header bit and archive record type 2; field 7 contains its seed, and the derived scalar is 48 bytes.

Native handles begin with `53 01`. Credential wrapping uses HKDF-SHA256 label `S3Key-wrap-v1`; HMAC extension seeds use `S3Key-hmac-secret-v1`; Large Blob keys use `S3Key-large-blob-v1`. Extension derivation binds the RP hash, handle nonce and flags; HMAC seed derivation also includes its UV selector.
