# GTX 570 diagnostic lab procedure

**Do not bind this package on a daily-use system or a primary GPU. Physical testing requires separate explicit authorization.** The most a successful identification can produce is a debugger message followed by intentional start failure. Expect loss of output on that card. Device Manager may report Code 10. A start error alone proves nothing about BOOT0.

## Before retrieving hardware

1. Check the exact commit in the Ferrox WDDM diagnostic workflow. Require green portable tests, MSVC build, InfVerif, Inf2Cat and signing. Download Ferrox-x64-diagnostic and compiler-log from the same trusted run. Review imports and compare SHA256 values in hashes.txt against Get-FileHash for all three package files and the public certificate. Inspect the workflow before trusting its outputs.
2. Have a Windows driver reviewer check the DDI version and lifecycle, powered PCI access, bus translation, resource flags, removal behavior, hardware IDs and recovery plan. Only stock 1280 MiB boards are in scope. No VRAM size is inferred.
3. Prepare a disposable x64 Windows lab installation (build 19041 or newer) with a separate primary adapter, kernel debugger, bootable recovery media, disk image and recovery keys. Rehearse image restoration. Use an already approved test-signing environment. The default CI identity is self-signed and unique to each build; optional persistent lab signing is documented in [SIGNING.md](SIGNING.md). Its public CER confers no automatic trust. Never use this package to change production trust or boot security. If policy blocks the package, stop.
4. In that environment verify the signatures and catalog membership with SignTool under the lab test trust policy, for example `signtool verify /v /pa /c ferrox.cat Ferrox.sys` and repeat for Ferrox.inf from the package directory. Check the embedded SYS signature too. Authenticode trust alone does not establish kernel load eligibility. Rehearse staging and removal in an isolated snapshot without the GPU.
5. Obtain explicit hardware authorization before fitting or testing the card.

## Authorized lab only

Keep the secondary adapter as boot display. Record the target instance path and original published INF in Device Manager. Confirm the hardware ID matches the INF including VGA class. Export the existing third-party package with `pnputil /export-driver oemNN.inf E:\backup` using the actual original INF number. Keep a known-good driver available offline.

Stage with `pnputil /add-driver Ferrox.inf` from package and record the newly published oem number. Staging alone does not force selection. With the debugger attached and IHVVIDEO informational output enabled, use Device Manager on only the verified secondary GTX 570, Update driver, Browse, Let me pick, Have Disk, and select Ferrox.inf. Stop on any mismatch. Capture PCI ID, BOOT0, chipset, optional DCB route and read-only POST mapping messages and start result. A secondary GPU can lack a POST framebuffer. Expect c8 for GF110. Never retry automatically.

## Restore immediately

Roll back the target through Device Manager or select the backed-up driver. Identify Ferrox by provider and original filename using `pnputil /enum-drivers`. Remove only its published package with `pnputil /delete-driver oemNN.inf /uninstall`. Restore the original package if needed, reboot and verify both adapters. On boot failure use WinRE, identify the offline Windows volume, inspect `dism /Image:D:\ /Get-Drivers` and remove only the confirmed Ferrox package with `dism /Image:D:\ /Remove-Driver /Driver:oemNN.inf`, substituting the actual drive and number. Restore the image if uncertain. Revert test trust with the snapshot.

## V0.5.0-rc1 evidence capture
Run `ferrox-monitor.exe capture.txt` on a complete, single-driver-load debugger capture. Its per-adapter diagnostic verdict requires a contiguous Add/Start/Identify/POST/StartResult sequence, matching GF110 identity and coherent gates. Missing POST is a legitimate diagnostic outcome, not desktop qualification. Capture reset or missing events as failures requiring investigation. Preserve raw logs and package hash. No GPU stress test, sensor setup, live scanout or native submission is approved by this procedure.

The updated native backend reads additional whitelisted BAR0 pages. Re-review the exact commit and all register access before any lab binding. Candidate HPD, VRAM, thermal and tach observations do not establish display readiness.

## Optional v0.5.3 installer-assisted lab binding
After all prerequisites above and independent review, run the setup's lab-only diagnostic install action. The helper checks for an AMD primary desktop and exactly one matching present GTX 570, exports its currently installed OEM package into a fresh backup folder, records the instance/INF, rechecks selection, and calls DiInstallDevice for the single selected compatible Ferrox INF. It requires a second typed confirmation. It refuses ambiguous or missing devices and never changes signing policy or reboots. A return of success means only that Windows accepted the install operation, not that StartDevice succeeded. Capture debugger evidence and restore as above. v0.5.3 did not automatically roll back. v0.5.4 attempts restoration and verifies the original provider, INF and started state; manual restoration remains the required fallback and must be rehearsed. CI exercises matching rules only, not a real device. The helper's AMD-primary check does not prove that the target drives no secondary monitors: disconnect them and independently verify lab topology before use.

For staging failure `0x800B0109`, follow [SIGNING.md](SIGNING.md) in the isolated lab. The updated setup checks exact machine root/publisher trust and certificate validity before staging; diagnostic binding is disabled until staging succeeds in that session. This does not bypass Windows kernel policy.

## v0.5.4 device inspection and removal
The GUI adds a read-only target check and a non-forced removal action for the exact staged package. It requires a healthy original NVIDIA driver on the single GTX 570 and an AMD primary display; ambiguous package identity or in-use removal fails closed. Backup and logs are retained. No boot policy or trust settings are altered. VM and physical recovery verification remain required.
