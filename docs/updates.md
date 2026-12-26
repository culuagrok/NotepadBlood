# Local release updates

Updates are off by default. The app checks a local copy of a signed release, with no web service or scheduled task. It never launches the staged executable. Startup checks run in the main window only, on a background thread.

## Configure an installation

1. Obtain the publisher’s RSA-3072 public key file (`.pub`) independently from someone you trust. A replacement key supplied alongside an untrusted release would allow that supplier to authorize its own updates.
2. Place `NotepadBlood.exe` and `NotepadBlood.exe.sig` together in a separate staging folder on a fixed local drive. Keep the installed app in its own writable, trusted folder. Network drives and paths through links or junctions are rejected.
3. In **Help → Update settings**, choose **Yes**, select the staged executable and select the trusted public key. Choose whether to check on startup. The app stores the selected path, a copy of the public key, and the automatic-check option in the Updates section of `%LOCALAPPDATA%\NotepadBlood\preferences.ini`.
4. Use **Help → Check for updates** in the main window for an immediate check. A manual check reports missing files and signature failures. Startup checks stay quiet unless a verified newer build is available.
5. Review the release path and build time before approving installation. Close all windows and reopen the application when you are ready. The current session stays open until you close it.

Choose **No** in **Update settings** to remove the saved source and disable checks. To change the key or folder, repeat setup. Keep both the installation folder and user profile protected against untrusted writers.

## Prepare a release

Build with `scripts/build.ps1`. Packaging embeds the UTC build time in resource 204. Newer means a strictly later packaging timestamp, so maintain accurate publisher clocks and only sign approved releases. The update mechanism replaces the executable alone. Use a full installation for changes to WebView2Loader.dll or other adjacent files.

After packaging, copy the final executable to your local staging folder. Run the signing helper with PowerShell 7 and an existing dedicated RSA-3072 key. This example uses a certificate with an accessible RSA private key in the current user's personal certificate store. The certificate is a key container here. The app verifies the pinned key directly.

```powershell
$certificate = Get-Item "Cert:\CurrentUser\My\$thumbprint"
$key = [Security.Cryptography.X509Certificates.RSACertificateExtensions]::GetRSAPrivateKey($certificate)
try {
    ./scripts/update.ps1 -Executable 'D:\Releases\NotepadBlood.exe' `
        -SigningKey $key -PublicKeyPath 'D:\Publisher\notepad.pub'
} finally {
    $key.Dispose()
}
```

The helper writes a detached RSA PKCS#1 SHA-256 signature over every byte of the executable. It exports only the public key in Windows PUBLICKEYBLOB format. Distribute this key through an independently trusted channel and keep the signing key private. Signing must follow all changes to the executable, including resource updates. The checker accepts files up to 64 MiB.

## Recovery

The installer writes the verified bytes beside the installed executable, renames the running image to `NotepadBlood.exe.previous-<build ticks>`, then renames the new file into place. It attempts to restore the previous filename if the second rename fails. These steps are separate, so interruption may require manual recovery. For rollback, close all windows, preserve the current executable under a different name if present, and rename the desired backup to `NotepadBlood.exe`. No elevation is requested.

## Run the update tests

From the project root, run `scripts/test-updates.ps1` in PowerShell 7. The test creates an isolated folder under `build`, with its own preferences file, temporary RSA key, two timestamped test executables and a backup. It verifies the signature, rejects a wrong key, tampering and stale builds, then checks the installed and backup hashes. It leaves the disposable folder in place for inspection.
