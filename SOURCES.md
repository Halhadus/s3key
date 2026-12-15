# Sources and licenses

S3Key source is GPL-3.0-or-later; see LICENSE. U2CDKey firmware, archive tools and native tests are reused from Halhadus/u2cdkey at db5e1e670d644130835ef4eb9dffc8c35f1bdb07, under the same license.

- ESP32-S3 hardware and bootloader code in `source` is adapted from ESP-IDF v5.5.6 (`880a203ae603d08a94d06aa01e0d6761958e5e9e`). Original Espressif notices and the Apache-2.0 license in `licenses/Espressif-Apache-2.0.txt` are retained. Xtensa headers retain their file-specific Cadence/Tensilica permission notices.
- USB device, HID, queue and ESP32-S3 DWC2 code in `source` is adapted from TinyUSB (`9ca6c40439c2b75dd9edd6dcdcf02eb5f759e0e5`). Original copyright notices and the MIT license in `licenses/USB-MIT.txt` are retained.
- Monocypher 4.0.3, ab2b16dd619ad5f6979a4fbe69cfa324a6fcc35f: BSD-2-Clause option, with the shared SHA-512 round-body adaptation and external-backend hook; LICENSE.md remains. Ed25519 curve arithmetic remains software; a documented external SHA-512 hook uses the local SHA backend on target and retains the original reference path on host.
- TinyCrypt, cf24c907a61c01bc2c4e1ee0ae24457c27a840a2: BSD-3-Clause; vendored HMAC/HMAC-DRBG/utilities subset. The SHA-256 adapter uses a Mbed TLS state. License and notices remain.
- Native reference tests use Mbed TLS v2.28.10 subset (2fc8413bfcb51354c8e679141b17b3f1a5942561, Apache-2.0 option), BearSSL 7bea48e5e850ab4cafbe68d3765cdaba13a86d6f (MIT) and OpenSSL host linkage. The retained five BearSSL constant-time AES sources provide the target AES-192 fallback; the Mbed TLS 2 reference subset is host-only.
- Python cryptography, cbor2 and python-fido2: external host dependencies, not vendored; retain their upstream licenses.

Hardware integration references: polhenarejos/pico-fido (b97372c307cecc9136927cdd7cae133ee8702908) and librekeys/pico-fido2 (bb03bd974cc6c7735c6d821854413c14cbf17e54). Protocol reference: FIDO CTAP 2.3 Proposed Standard, 2026-02-26, https://fidoalliance.org/specs/fido-v2.3-ps-20260226/fido-client-to-authenticator-protocol-v2.3-ps-20260226.html . Hardware reference: Espressif ESP32-S3 datasheet, ESP-IDF security/OTA/HMAC/DS/RNG documentation and SoC register definitions.

- Mbed TLS 3.6.8, `82e69999f91126589a28b70dd75b69fbcabe2711`: the vendored headers and selected crypto sources in `third_party/mbedtls3` build target services and native tests. Apache-2.0 option; original LICENSE and source notices retained. Local AES/SHA process hooks and MPI entry points provide hardware acceleration.

Protocol specifications: previewSign version 4 (`https://yubicolabs.github.io/webauthn-sign-extension/4/`), ARKG draft-bradleylundberg-cfrg-arkg-08/10, RFC9380 expand_message_xmd/hash_to_field, RFC5869, RFC7748, RFC8017, RFC4493, USB CCID 1.1 and FIDO ISO7816 transport framing. The ESP32-S3 DS encrypted-parameter format is checked against the SDK's documented structures and crypto-driver vectors.

Host-only emulation uses Espressif QEMU `esp_develop_9.2.2_20260417` (commit `40edccac415693c5130f91c01d84176ae6008566`, GPL-2.0-only), Xtensa GDB `17.1_20260402` and Espressif ROM ELF package `20260528`, installed externally using `tools/toolchain.json`. QEMU machine/eFuse layouts and official SDK security APIs define the test integration. The emulator runs its bundled ESP32-S3 rev0 ROM and uses the official ROM ELF for debugger symbols.

Emulator reset initialization follows `SPI_MEM_MISC_REG(1)` / `SPI_MEM_CS1_DIS` in ESP-IDF's `components/soc/esp32s3/register/soc/spi_mem_reg.h` and the [QEMU generic loader](https://www.qemu.org/docs/master/system/generic-loader.html).

Application protocol references: OpenPGP Smart Card Application 3.4.1, NIST SP 800-73 PIV card interfaces, RFC4226, RFC6238, and the published YKOATH/PIV command specifications.

- EFF large word list: `client/assets/words.txt`, [EFF dice-generated passphrases](https://www.eff.org/dice). CC BY 3.0.

- Public Suffix List: `client/assets/public_suffix_list.dat`, https://publicsuffix.org/list/public_suffix_list.dat, MPL-2.0.
