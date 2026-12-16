# Ferrox Panel v0.5.8-RC.2

The Windows x64 Panel tracks a single present GTX 570 (1081 or 1086). The bundled diagnostic INF remains 0.5.7.0 and deliberately refuses startup. Panel installation does not select a driver.

## Install and check

Download FerroxSetup-x64 from the WDK workflow. Run FerroxSetup.exe and choose Install package. Open Ferrox Panel from Start. The separate FerroxControlCenter-x64 workflow builds a portable copy. Keep the portable EXE at a fixed location if you enable background checks.

Overview reads Windows PnP status, instance, provider, INF and driver version. Drivers checks the newest 100 GitHub releases on launch and every six hours. Settings selects Stable, Beta, Developer or Laboratory. The optional per-user background worker starts at next sign-in via HKCU Run. It only checks and downloads. Disabling it removes the startup entry and ends the worker on its next cycle.

The folder %LOCALAPPDATA%\Ferrox\Panel holds settings, package cache, pending verification and history. The worker runs without elevation. Recovery opens Windows restart options and the existing backups. Each diagnostic extraction has a separate Diagnostic-* folder. Setup retains its explicit diagnostic lab controls, exact-device backup and restoration checks. See [BRINGUP](../docs/BRINGUP.md). Code 14 remains pending until Windows reports the result. A healthy original driver is recorded separately from a successful Ferrox start.

## Publish a compatible release

Use an independently controlled RSA release-signing certificate. Keep the private key out of the repo, builds and client. On a trusted Windows machine with PowerShell 7 and the key in CurrentUser\My run the following after validating the exact installer.

```powershell
.\control-center\New-ReleaseManifest.ps1 -Setup .\FerroxSetup.exe -Tag v0.5.8-RC.2 -Driver 0.5.7.0 -Device 1081 -Thumbprint $releaseThumbprint
```

Use -Subsystem for a board-specific eight-digit ID. One manifest targets one device ID. Publish FerroxSetup.exe, ferrox.json and ferrox.sig together on the matching GitHub release. Distribute release.cer and its independently verified SHA-256 fingerprint to testers. Import the public certificate once in Settings. This pins the release key locally without changing Windows trust. The Panel rejects unsigned or altered payloads and rechecks the cached hash before opening Setup.

Stable tags use vX.Y.Z. Suffixes -beta, -lab, -dev and -RC accept an optional numeric iteration such as -RC.2. RC and dev map to Developer. Set prerelease on experimental GitHub releases. The current Panel accepts newer versions including v0.5.8 Stable. The first RC is installed manually.

## Qualification

Run FerroxControlCenter.exe with --self-test and --ui-test. Both use temporary state. Validate a real signed newer release, interrupted download, mismatched hardware, backup, cancellation, Code 14 and post-reboot recovery on an isolated Windows lab system before promoting Stable. Automatic diagnostic binding, unattended reboot and operational GF110 startup are outside this RC.

## RC to RC.2

Use Developer on the first RC to discover v0.5.8-RC.2. The Stable channel excludes prereleases. The WDK workflow tests the first RC client against the newly built Setup using a temporary RSA signature, fixture release metadata and a prefilled download cache. It exercises extraction without changing drivers. This check does not publish a release or enroll a key. Verify the GitHub download on a lab system with the maintainer-signed assets published before claiming end-to-end readiness.
