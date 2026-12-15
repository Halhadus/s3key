# Architecture

## Components

The firmware runs on CPU0 with a local startup, interrupt dispatcher, allocator and event loop. Application, USB and hardware code is in `source/`; the bootloader is in `source/bootloader/`.

| Component | Responsibility |
| --- | --- |
| `codec.c` | Bounded CBOR/TLV encoding and decoding |
| `ctap.c`, management/archive handlers | CTAP commands, token policy, extensions and archive transactions |
| `credentials.c`, `storage.c` | Authenticated handles, resident records, counters, journal and Large Blobs |
| `u2f.c` | U2F APDUs and local registration attestation |
| `transport.c` | CTAPHID framing, channels, cancellation and shared request ownership |
| `ccid.c`, `ccid_usb.c` | CCID frames, card/APDU state and USB class integration |
| `smartcard.c`, `openpgp.c`, `piv.c`, `oath.c` | ISO APDU dispatch and application authorization |
| `objects.c`, `vault_store.c`, `object_store.inc` | Independent authenticated card and vault journals |
| `vault.c`, `vault.h` | Channel-bound Vault HID protocol, authentication and encrypted-record commands |
| `card_keys.c`, `card_ds.c` | Application key operations |
| `usb_app.c`, `led.c` | USB descriptors/OTG and GPIO/RMT status output |
| `crypto_core.c`, `crypto_service.c`, `crypto_adapters.c` | Randomness, crypto APIs and hardware adapters |
| `credential_signing.c`, `monocypher_sha512.c`, `arkg.c` | Ed25519, SHA-512 adapter and ARKG |
| `sealing.c` | KEY0-derived authenticated storage-master sealing |
| `platform.c`, `main.c`, `selftest.c` | Platform checks, protected storage access, presence and startup |
| `update.c` | Owner-authorized application OTA |
| `source/bootloader/guard.c` | Protected-root check and USB ROM download lockdown before first-boot provisioning |

## Flash layout

| Region | Offset | Size |
| --- | --- | --- |
| Signed bootloader reservation | 0x000000 | 60 KiB |
| Partition table | 0x00f000 | 4 KiB |
| OTA selection data | 0x010000 | 8 KiB |
| Alignment reserve | 0x012000 | 56 KiB |
| OTA application 0 | 0x020000 | 512 KiB |
| OTA application 1 | 0x0a0000 | 512 KiB |
| Credential journal | 0x120000 | 1376 KiB |
| Large Blob bank 0 | 0x278000 | 32 KiB |
| Large Blob bank 1 | 0x280000 | 32 KiB |
| Password vault | 0x288000 | 1248 KiB |
| Application objects | 0x3c0000 | 256 KiB |

The Flash layout is defined by `source/layout.h` and `partitions.csv`. Build verification checks source constants and the compiled table. The bootloader accepts the fixed partition layout and selects between the two application slots. The encrypted `credentials` partition contains the journal and both Blob banks. The encrypted `objects` partition stores OpenPGP/PIV/OATH keys, certificates, PIN verifiers and counters; FIDO operations and reset cannot write it. The encrypted `vault` partition holds password-manager records and authentication state. Application OTA preserves FIDO, vault and card storage.

Protocol secrets, request buffers and Mbed TLS allocations use internal memory. The 32 KiB Large Blob staging buffer uses encrypted PSRAM and is cleared when the transfer ends or is aborted.

## Request processing

USB callbacks assemble messages or record cancellation/reset events. The event loop dispatches protocol handlers outside those callbacks. Cooperative polls service USB during presence waits, storage operations and crypto work. HID KEEPALIVE distinguishes PROCESSING from UPNEEDED; CCID uses time-extension responses.

Only one request owns the authenticator at a time. [USB transport arbitration](usb.md#request-ownership) serializes HID and CCID access. Disconnect/suspend resets sessions and cancels authorization before an operation's commit boundary.

PIN tokens carry permissions, lifetime and optional RP binding. Management/assertion continuations expire and are invalidated by incompatible requests. A disconnect after publication can leave a committed operation without a host acknowledgment.

The event loop waits for USB events and pending deadlines. CPU frequency and thermal limits are described in [power management](power-management.md). The runtime configures the watchdog, stack guard and [memory protection](../SECURITY.md#runtime). The radio stacks, network services and unrelated USB classes are excluded.

## Credential representation

Native handles are 64-byte AES-256-CCM envelopes. Their authenticated header identifies credential policy/algorithm; the RP hash is authenticated data. The payload contains a 32-byte private value: a P-256 scalar, Ed25519 seed or ES384 derivation seed. ES384 expands its seed into a P-384 scalar as defined in [crypto](crypto.md). Forged flags or an unrelated RP fail handle authentication.

Resident records retain RP/user metadata, blobs, extension secrets and policy. Imported resident credentials retain external IDs of up to 1023 bytes. RP metadata is shared, and 16-bit indices represent all 512 credential/RP slots. The journal accommodates maximum-length imported IDs and metadata, including GC reserve.

Device-bound credentials use persistent counter leases. Leases avoid a Flash commit for every signature; reboot may skip unused values. Backup-eligible credentials use zero counters and carry their backup flags. Archive eligibility is set at credential creation and does not retroactively export device-bound keys.

## Journal and atomic publication

Journal records contain a 16-byte metadata header, a separate 16-byte publication marker, a payload padded to 16-byte Flash units and a 16-byte HMAC-SHA-256 tag. The tag authenticates the complete metadata header and unpadded payload. Its key is derived by KEY0 upstream HMAC over `S3Key-journal-auth-v3`. The marker must match the metadata header's complement and is written last, so readers ignore incomplete publication. CRC supplies an additional corruption check.

Sector headers also carry a 16-byte HMAC tag binding their generation and replaced sector generation. Sector initialization writes the tag before its publication header. Garbage collection authenticates copied records and publishes a replacement before erasing the source. The Flash adapter checks raw erased units before encrypted writes and never overwrites a programmed 16-byte unit. Raw-erased ranges are treated as erased rather than as decrypted garbage.

Large Blob input is staged in RAM and checked for continuity/integrity before any bank erase. Identical arrays reuse the published bank without writing it again. Changed arrays are written to the inactive bank and verified before a journal publication selects them. An incomplete transfer leaves the published bank available without erasing the inactive one. Archive import uses a transaction boundary so unpublished imported credentials are discarded on abort or reboot. [Archive format](archive-format.md) specifies the wire representation.

## Startup and trust

Startup checks platform/security prerequisites, initializes entropy/DRBG and runs crypto self-tests. It validates both credential and application-object storage before enabling normal commands. Pending OTA candidates use read-only validation; blank storage is initialized after confirmation. USB confirmation timing and rollback are described in [updates](updates.md#startup-confirmation). Storage failures enter recovery without an automatic reset.

The storage master is sealed using a key derived by KEY0 upstream HMAC. DS uses KEY1's downstream purpose and separately encrypted RSA parameters. These authorities are distinct from the ES256 update-owner key and RSA Secure Boot signer. [Security](../SECURITY.md) defines their allocation and failure boundaries.

Request completion clears crypto peripheral state and scrubs unused stack space. [Crypto services](crypto.md#key-validation-and-cleanup) specifies validation and cleanup.

## Application objects

The 256 KiB object partition uses two 128 KiB banks. Bank headers seal the application master under a KEY0-derived wrapping key, independently of FIDO storage. Records use AES-256-CCM with object ID, length and nonce authenticated; headers and publication markers use aligned encrypted Flash writes. PIN verifiers, HOTP counters, private keys and certificates share this journal. Namespace IDs isolate OpenPGP, PIV and OATH.

An update appends a new authenticated record and publishes it last. Compaction copies live records into the other bank and publishes its header only when copying is complete. Multiple effective object changes, nonempty application reset and key moves use this bank switch atomically. A failed write invalidates the in-memory index until reload. Corrupt authenticated records fail closed. Live state is limited by one bank and 192 indexed objects; individual values are at most 8192 bytes.

Identical object writes authenticate and compare the existing value without programming Flash. Batch updates discard unchanged entries; one effective change follows the single-object append/compaction path, while multiple effective changes use the atomic bank switch. Missing deletions and empty namespace clears are no-ops.

FIDO reset leaves application objects intact. Each application reset clears only its namespace. Signing trust, device roots and partition layout are preserved by every application reset.
