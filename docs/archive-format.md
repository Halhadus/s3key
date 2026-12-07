# Credential archive format

Archives are canonical CBOR files containing `{1: headerBytes, 2: records}`. `headerBytes` is the canonical encoding of the header map. Each record is an untagged COSE_Encrypt0 array `[protected, {5: nonce}, ciphertextAndTag]`. Duplicate keys, indefinite lengths and trailing data are rejected.

| Header key | Value |
| --- | --- |
| 1 | `S3KA` |
| 2 | Format `1` |
| 3 | 16-byte random Argon2id salt |
| 4 | 9-byte random nonce prefix |
| 5 | KDF parameters `{1: 65536, 2: 3, 3: 4}`: KiB, iterations, lanes |
| 6 | Total encrypted record count, 1–1088 |
| 7 | `argon2id` |

Argon2id derives a 32-byte archive key from the UTF-8 passphrase on the host. COSE algorithm 31 selects AES-256-CCM with a 13-byte nonce and 16-byte tag. Protected headers are the canonical encoding of `{1: 31}`. Record `i` uses `noncePrefix || uint32BigEndian(i)`. The external AAD is `SHA256(headerBytes) || uint32BigEndian(i)`, encoded in the COSE `Enc_structure`. A fresh salt and nonce prefix are required for every archive. The complete header, index, ciphertext and final record count are authenticated.

Archive transfers use CTAP command `0x50`. The prototype configuration identifier is `0x2876d868eeca4417`.

## Passkey records

Plaintext records are canonical CBOR maps with exactly the following fields. Binary fields retain their original bytes.

| Key | Field | Representation |
| --- | --- | --- |
| 0 | Record type | `0` |
| 1 | Credential ID | 1–1023 bytes |
| 2 | RP ID | UTF-8 text, 1–253 bytes |
| 3 | User handle | 0–64 bytes |
| 4 | User name | UTF-8 text, up to 64 bytes |
| 5 | Display name | UTF-8 text, up to 64 bytes |
| 6 | Algorithm | ES256 `-7` or Ed25519 `-8` |
| 7 | Private key | 32-byte big-endian P-256 scalar or Ed25519 seed |
| 8 | HMAC credentials | UV seed followed by non-UV seed, 64 bytes; empty when absent |
| 9 | Large Blob key | 32 bytes; empty when absent |
| 10 | Credential blob | Up to 64 bytes |
| 11 | Credential protection | `1`, `2` or `3` |
| 12 | Payment credential | Boolean |
| 13 | Backup eligibility | `true` |
| 14 | RP name | UTF-8 text, up to 64 bytes |
| 15 | Signature counter | `0` |
| 16 | Public key | P-256 X/Y, 64 bytes; Ed25519, 32 bytes |

Import validates record types, field lengths, the private/public key pair and complete Large Blob data before opening a device transaction. It preserves credential IDs and the supplied HMAC seeds without additional derivation. Imported credentials are resident, backup eligible and backed up. Unsupported algorithms, nonzero counters and unknown record fields are rejected.

## Large Blob records

The global serialized Large Blob array uses `{0: 1, 1: offset, 2: totalLength, 3: chunk}`. Chunks are consecutive, at most 512 bytes, and cover the complete 17–32768-byte array. The array's trailing SHA-256 integrity value is checked before publication. Importing these records requires an empty destination.

## Local JSON representation

`archive inspect --input backup.s3ka --output private.json` decrypts an archive to its local JSON representation with file mode 0600. `archive create --input private.json --output backup.s3ka` encrypts that representation. The top-level object contains `records`.

Passkey fields are `type: "passkey"`, `credential_id`, `rp_id`, `user_handle`, `user_name`, `display_name`, `key`, `hmac_credentials`, `large_blob_key`, `cred_blob`, `cred_protect`, `payments`, `backup_eligible`, `rp_name` and `counter`. Binary values use unpadded base64url. `key` contains unencrypted PKCS#8 ASN.1 DER; the JSON file therefore contains private material. HMAC credentials retain UV/non-UV order. Names default to empty text, optional binary fields to empty bytes, protection to 1, payments to false and counter to zero. Backup eligibility must be explicitly true.

Large Blob fields are `type: "large-blob"`, `offset`, `total` and base64url `data`. Preserve the complete array and its keys together. A passkey without its original extension secrets cannot reproduce the original PRF or Large Blob access.

## ES384 records

Record type `2` represents ES384; type `0` represents ES256/Ed25519, and type `1` represents Large Blob chunks. Type 2 has the same 17 fields, algorithm `-35`, a 32-byte derivation seed at field 7, and a 96-byte P-384 X/Y public key at field 16. The derivation is specified in [crypto](crypto.md). Local JSON carries the actual P-384 PKCS#8 key plus `key_seed`; both must match. Import requires the seed/key pair to match.

A complete archive has at most 1024 passkeys plus 64 Large Blob chunks. Preview signing handles are bound to the credential secret and RP; preserving an eligible credential's key, ID and extension secrets preserves its preview capability.
