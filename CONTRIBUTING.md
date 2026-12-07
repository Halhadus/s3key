# Contributing

Firmware is C; host tools are Python. Keep protocol logic independent of platform drivers and limit changes to the relevant code. New SDK dependencies must be pinned and their licenses recorded in SOURCES.md.

Run native tests for protocol/storage changes and build the target image for firmware changes. Validate USB interoperability, entropy, power interruption and provisioning on hardware. Add tests for behavior changes. Keep all generated files, private keys, dependencies and virtual environments under workspace.

Do not commit device credentials, decrypted archives, owner signing keys or eFuse key material. Security reports should describe the affected source version and a reproducible trigger without publishing private keys.
