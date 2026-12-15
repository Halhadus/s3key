# Password vault

The vault stores logins and folders on S3Key. A login contains a name, username, password, URI rules and notes, and can be linked to passkeys and TOTP accounts. The vault supports up to 256 entries, including folders, with a 2 KiB encrypted entry limit. See [client](client.md) for installation and autofill.

## Access and locking

Vault contents are encrypted and protected by a master password of at least 12 characters. Unlock the vault to view, edit or fill logins. The master password can be changed without deleting entries.

The default inactivity timeout is five minutes and can be changed in Settings. Disconnecting or switching devices, locking or suspending the desktop session, and backgrounding the Android client lock the vault. On Linux, locking when the window is hidden or minimized is configurable. If vault contents change outside the client, unlock again to reload them.

Eight failed authentication attempts block access until the vault is erased. Erasing the vault requires holding the device button for five seconds and deletes its logins and folders without erasing passkeys or OATH accounts.

## Login matching and linked accounts

A login can contain up to eight URI rules. Matching modes are base domain, host, exact, starts-with, regular expression and never. Settings controls the default mode and equivalent-domain groups. Android application URIs use `androidapp://package.name`.

Register passkeys through FIDO before linking them to a login. To link a TOTP account, select an existing account or create one in the login editor. The editor accepts Base32 secrets, OTP setup URIs and QR images. Save the login to retain the link. A newly created OATH account remains on the device even if the login editor is cancelled. Linked TOTP filling follows the account's OATH password and touch requirements. Settings controls whether linked TOTP is included when filling a login.

If Android locks the vault while choosing a QR image, import the account through One-time passwords and link it after unlocking.

## Backup and restore

Encrypted `.s3vault` backups use a separate backup password. They include logins, folders, all OATH accounts (including unlinked accounts), their secrets, counters and policies, and login–TOTP links. Passkeys and their links are not included; use S3KA archives for exportable passkeys. The OATH access password is not backed up.

Export requires an unlocked vault, the OATH password if configured and a device touch when prompted. Repair links to missing TOTP accounts before exporting.

To restore, unlock the destination vault and enter the backup password and the destination OATH password if configured. Import appends entries and rejects conflicting OATH account names rather than overwriting them. An interrupted restore may leave partial records; inspect both the vault and One-time passwords before retrying.
