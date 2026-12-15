# Ferrox Control Center — interactive UI prototype

A standalone Windows x64 WinForms prototype (no driver installation or administrator privileges required). Graphite, silver and red theme. Download the FerroxControlCenter-x64 artifact from the Control Center workflow, extract it, and run FerroxControlCenter.exe. This executable does not modify the driver or Windows signing policy.

Pages: Overview, Drivers, Performance, Hardware, Diagnostics, Settings. Update and rollback are a local simulated state machine, not live releases; all sensor readings are fabricated and marked simulated; the overlay is a floating desktop window, not injected into a game. Hardware specifications are a reference profile, not detection results. Logs are local demo activity and export only when requested. No network calls, device access, background service or privileged code. Preferences and demo versions reset on exit.

Build on Windows using the .NET Framework C# compiler:
```powershell
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /warnaserror+ /out:FerroxControlCenter.exe /reference:System.Windows.Forms.dll /reference:System.Drawing.dll "$pwd\control-center\Program.cs"
```

CI builds the EXE, tests update/cancel/rollback/channel behavior, and constructs all six pages. Visual review on physical Windows and live updater/telemetry integration remain open. Real updates require persistent lab or production signing, an authenticated release manifest, package verification, explicit user consent, recovery and verified startup. The prototype does not change Ferrox driver version.
