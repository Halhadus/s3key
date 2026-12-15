# Client

The S3Key client runs on Linux and Android. It manages the [password vault](vault.md), passkeys, OATH accounts, OpenPGP and PIV.

## Build and installation

On Linux, install Flutter, Python 3, Clang, CMake, Ninja, pkg-config and GTK3, X11 and Xi development packages. The client requires OpenSSL 3 and [PC/SC setup](smartcard-applications.md) for smart-card applications. From the project root:

```sh
make -C client linux
./s3key gui
```

Run `make -C client check` for analysis and tests. The default build directory is `client/workspace/build/client/linux`; set `S3KEY_WORKSPACE` to use another workspace. From `client/`, use `makepkg` on Arch Linux or `dpkg-buildpackage -b -us -uc` on Debian to build an installable package.

The system tray requires a compatible desktop tray host. GNOME requires an AppIndicator/KStatusNotifierItem extension. Settings controls whether closing the window keeps the client in the tray.

For Android, install Flutter, JDK 17 and the Android SDK. From `client/`, run `python3 tools/build.py android --debug` to build an APK. Release builds omit `--debug` and require `S3KEY_ANDROID_KEYSTORE`, `S3KEY_ANDROID_STORE_PASSWORD`, `S3KEY_ANDROID_KEY_ALIAS` and `S3KEY_ANDROID_KEY_PASSWORD`. Connect S3Key over USB and grant the client access when prompted.

## Autofill

Build the Firefox extension with `make -C client extension`. The ZIP is saved in the workspace's `packages` directory. Firefox 126 or later is required. Use a Mozilla-signed XPI for permanent installation.

Linux packages register the Native Messaging host. For a local build, copy `client/packaging/rocks.halhadus.s3key.json` into `~/.mozilla/native-messaging-hosts/` and set its `path` to the absolute path of the built `native-host` executable.

Unlock the vault to view matching logins or search all logins. The popup can fill credentials and linked TOTP codes, lock the vault, or open the client to create and edit logins. **New login from TOTP QR** and **Scan TOTP QR** import a visible setup QR code. Scanning is local. Filling other destinations or HTTP pages requires confirmation in the client; forms are not submitted automatically.

On Android, enable S3Key in system Autofill settings. Select a login when filling an application or a supported browser. Browser matching depends on the website information reported by the browser.

## Device management

Overview displays device health, storage and application status. Passkeys uses the FIDO PIN and supports S3KA import/export. OpenPGP, PIV and OATH use their own authentication. Key replacement, deletion and reset require confirmation.

One-time passwords supports manual Base32 entry, `otpauth://` URI import and QR image files for TOTP and HOTP. Review the imported fields before saving. TOTP uses a 30-second period; setup QR images must fit within 4 MiB and 12 million pixels. For available algorithms and account limits, see [OATH](smartcard-applications.md#oath).

SSH supports FIDO security-key files and OpenPGP authentication-slot keys. The password generator supports random characters and word-list passphrases; its options are saved locally and shared with the vault login editor. Settings also controls clipboard lifetime.
