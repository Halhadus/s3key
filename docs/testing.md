# Testing

## Native tests

Prepare the host dependencies and run the native suite:

```sh
python3 tools/setup_workspace.py --offline
workspace/env/python/bin/python tests/run.py --functional --asan
```

Setup installs pinned Python packages. Test execution uses no network or attached device. Native libraries and cached objects are stored under `workspace/build`; ASan builds use `host-asan` and `crypto-asan`. UndefinedBehaviorSanitizer is always enabled. `--asan` additionally enables AddressSanitizer and requires the compiler's `libasan` runtime. Leak detection is disabled for the Python host process.

`--functional` selects protocol flows, independent crypto vectors, storage operations, read-only startup probes and host-tool checks. The complete suite also includes mutation corpora and repeated injected power-cut tests; omit `--functional` to select it.

`workspace/env/python/bin/python tools/static_check.py` checks Python syntax, the shell entrypoint, generated GetInfo and the fixed partition contract, then runs GCC `-fanalyzer` on storage, object/PIN dispatch, sealing, HID/CCID transport, startup, power and presence units. It requires GCC with analyzer support and does not execute the firmware.

## Coverage

The complete native suite contains the following test areas:

| Test area | Exercised behavior |
| --- | --- |
| CTAP/U2F | Registration/assertion signatures, GetInfo, discovery, allow/exclude lists, attestation and malformed requests |
| PIN/UV | Protocols 1/2, retry/block persistence, permissions, RP binding, expiry, policy changes and invalid authorization |
| CTAP extensions | HMAC creation/assertion paths, credential protection/blob policy, payments and encrypted metadata |
| Resident storage | Complete slot/index range, RP metadata, GC, counters, torn writes and reboot behavior |
| Large Blobs | Fragment continuity, complete 32 KiB limit, integrity and publication |
| Archives | Canonical records, secret/key consistency, ES384 mapping, encrypted envelopes and atomic import/abort |
| Crypto service | Curves, RSA sizes/paddings/raw operations, AES modes, CMAC, 3DES, hashes/KDFs, X25519 and Ed25519 verification |
| ARKG/signing | Independent derivation, raw-digest signatures, nested attestation, tamper rejection and UP/UV policy |
| HID | Fragmentation, channels, sequence/deadline errors, cancellation, keepalive, WINK and serialization |
| Presence | Button/touch equivalence, release/debounce/hold timing, cancellation, input exclusion and touch-driver calibration/sample freshness |
| Power management | CPU frequency limits, temperature sampling/hysteresis, sensor failures, peripheral activity and USB suspend/resume |
| CCID | Activation/select, short/extended APDUs, command/response chaining, malformed input, busy, abort and time extension |
| Smart-card applications | OpenPGP/PIV/OATH APDUs, independent signature/key-agreement checks, PIN/management authentication, OATH RFC vectors, object-journal interruption and namespace isolation |
| Updater | C updater with modeled image APIs, pre-erase authorization, digest/signature failures, exact descriptor/version matching and trusted downgrade acceptance, reserved-header validation and delayed reboot |
| Startup/roots | Application entrypoint and bootloader guard, USB confirmation timing, failure rollback and mandatory purpose/read/write protection and USB ROM download lock failures |
| Sealing/stack | Storage-master seal with independent HMAC/AES-CCM verification, authentication failure and preserved stack guard |
| Input mutation | Deterministic bounded CTAP/U2F malformed-input corpus with output guards and UBSan |
| Source tools | Pinned toolchain paths and checksums, workspace paths, source allowlist, hash-checked replacement and idempotence |
| Image adapter | Signed-image parsing, streamed encrypted writes, A/B selection and confirmation |
| Runtime drivers | Heap allocation and cleanup, clock transitions, GPIO writes, AES/SHA register processing and MPI operand encoding |
| Layout | Fixed source/binary partition contract and isolation of reserved application objects |

Native protocol tests compile the handlers and journal and substitute host Flash/platform code. They use an independent OpenSSL peer and python-fido2 clients. Crypto-service tests compile `crypto_service.c` with the vendored Mbed TLS sources, using a native software configuration, and compare against independent host implementations. Register-model tests compile the target AES/SHA/MPI adapters with an OpenSSL peripheral model. Native USB tests exercise the device core, HID/CCID enumeration and transfers; controller tests cover full-speed initialization, FIFO reset and timeout handling.

The Flash model records 16-byte program units and sector erases and supports interrupted/read/write failure cases. Functional tests check publication, repeat-write suppression, batch updates and persistent PIN/HOTP state. Device timing and endurance are covered by [device validation](device-validation.md).

## Generated metadata and target builds

```sh
workspace/env/python/bin/python tools/gen_info.py --check
workspace/env/python/bin/python tools/build.py
```

GetInfo generation must match its checked-in header. Build verification checks required crypto/security options, the source manifest, retained service symbols, partition layout, image signatures and slot bounds.

Pushes and pull requests run static checks, the functional native suite with ASan/UBSan and compile/verify the ESP32-S3 firmware. The manually dispatched firmware workflow additionally runs QEMU. CI creates disposable signing keys; installed devices require their existing signing authority.

The signed image can be verified with the project environment's `espsecure.py verify_signature --version 2 --keyfile KEY IMAGE`. Use the intended public/signing authority and verify bootloader and application images as appropriate. Keep private keys in the selected workspace.

## Target emulation

[Emulation](emulation.md) describes the pinned Espressif QEMU environment, virtual device state, ROM/Secure Boot checks, target crypto/storage calls, OTA state tests and unsupported peripheral boundaries. Run it explicitly with `tools/emulate.py test`; it is separate from native test discovery and uses the signed firmware image.

## Device validation

Use [device validation](device-validation.md) for USB/PC/SC interoperability, GPIO, entropy, hardware crypto, interrupted writes, endurance and recovery acceptance checks. QEMU coverage is specified in [emulation](emulation.md#test-coverage).

## Isolation of test state

Use disposable credentials and a separate signing workspace for destructive/reset/provisioning tests.

Store test results, dumps and private archives in workspace output paths.
