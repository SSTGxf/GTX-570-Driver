# Ferrox Graphics Driver

Built for forgotten silicon.

Independent Windows graphics driver research for EVGA GTX 570 (GF110/Fermi, 1.25 GB VRAM). The goal is to replace both NVIDIA kernel-mode and user-mode drivers, not wrap them.

## v0.6.0-alpha — firmware display

[First picture](docs/V060.md) adds a separate display-only driver, `FerroxDisplay.sys`. It draws the Windows desktop with the CPU on the framebuffer the video BIOS set up, at that one resolution. It writes no GPU registers. It compiles, signs and stages in CI but **has not run on a GTX 570 yet**. The read-only diagnostic is unchanged and still refuses to start.

## v0.5.9 development — GF110 startup diagnostics

[Startup capture guide](docs/V059.md) covers the 0.5.9.0 diagnostic package, read-only clock decoding, per-partition VRAM validation and identification checkpoints. Operational startup remains blocked. The current Panel release is v0.5.8-RC.2.

## v0.5.8-RC.2 — Ferrox Panel and updater

[Panel setup and release signing](control-center/README.md) covers the Windows hardware inventory, signed release downloads, background checks and post-install verification. The bundled driver is the v0.5.7 diagnostic. Start the Panel from the Windows Start menu after installing the local package.

## Windows diagnostic installer
The [WDK workflow](https://github.com/SSTGxf/GTX-570-Driver/actions/workflows/wdk.yml) builds a standalone `FerroxSetup.exe` artifact (`FerroxSetup-x64`) after driver packaging and an extraction self-test. It installs the diagnostic files locally and offers explicit lab-only driver-store staging. A separate explicit lab-only installation action attempts binding to one present matching GTX 570, requires an AMD primary display, exports the original OEM driver, and uses Windows device-specific installation. It checks machine certificate trust before staging and enables binding only after staging succeeds. It never imports trust, changes boot security or reboots. See [signing and 0x800B0109](docs/SIGNING.md). Follow [BRINGUP](docs/BRINGUP.md) before any binding. The setup EXE itself is unsigned; the embedded SYS/catalog are CI test-signed, not production signed.

## v0.5.7 development — hardware evidence and engine observation
[Version 0.5.7](docs/V057.md) records PCI subsystem identity, stable engine enable observations and ROM fingerprints; startup remains intentionally nonoperational.

## v0.5.6 development — physical evidence foundation
[Version 0.5.6](docs/V056.md) adds read-only PCIe link evidence, a baseline collection script and stricter trace analysis. No operational hardware startup is claimed.

## v0.5.5 development — signing reliability
[Version 0.5.5](docs/V055.md) adds precise signing diagnostics and a Windows CI trust, signature, catalog and staging gate. Persistent signing requires one-time maintainer provisioning. No functional startup or hardware qualification is claimed.

## v0.5.4 development — GF110 evidence and installer recovery
[Version 0.5.4](docs/V054.md) integrates a tested read-only GF110 evidence state machine and a device-specific diagnostic restoration attempt. No cold engine initialization or successful StartDevice is enabled. The setup also offers target inspection, logging and non-forced removal of the exact staged diagnostic package. A working graphics driver and normal production installer remain future milestones.

## v0.5.3 development (hardware-readiness work in progress)
[Version 0.5.3](docs/V053.md) hardens diagnostic reset admission and adds a WDK link check for the native display and DDC candidates. The distributed diagnostic remains read-only and intentionally fails start. Physical initialization, operational callbacks, power/reset and qualification remain incomplete.

## v0.5.2 development (fixed-display integration candidate)
[Version 0.5.2](docs/V052.md) adds a single-path pinned VidPN recommendation and native scanout session ownership, commit, visibility, presentation and teardown candidates. The fixed-display unit is still not linked into the active diagnostic SYS. A physical desktop has not been demonstrated.

## v0.5.1 development (diagnostic candidate, not a functioning display driver)
[Version 0.5.1](docs/V051.md) adds compile-only fixed-path cofunctional mode enumeration, pinned/pivot preservation, candidate session commit, mode-set lifetime corrections, stricter power-cache invalidation and a diagnostic monitor CLI regression test. No physical hardware test has occurred; StartDevice still refuses success.

## v0.5.0 development (not the functional display milestone)
[Native GF110 read-only diagnostic backend](docs/NATIVE-GF110.md) adds register observation for HPD, VRAM partitions, conditional temperature and raw tach. Native DDC and [fixed-display WDDM bridge](docs/FIXED-DISPLAY.md) candidates are compiled but not linked into the diagnostic SYS. All require board qualification; no hardware test has occurred.
Adds an end-to-end CPU shadow presentation session, diagnostic trace evidence checking and PCI bus-query hardening. [Qualification gates](docs/V050.md) remain open.
Adds [VRAM residency, offline command queue, sensor validity and display session research](docs/V049.md). No live GPU execution or display startup.
[Ferrox Monitor](docs/TELEMETRY.md) decodes debugger traces without any NVIDIA driver or hardware access. [Command research](docs/COMMANDS.md) adds an offline GF100 packet serializer and fence model, not GPU execution.
Includes v0.4.4 mocked DDC/HPD transport, fixed-mode path policy, CPU shadow-buffer presentation tests and reset quarantine. These are not operational display features. See [display development gates](docs/DISPLAY-NEXT.md).
[Display-only diagnostic](kernel/display) for x64 Windows 10 build 19041 or later. See [build and recovery gates](docs/BRINGUP.md). The miniport intentionally refuses start even on a matching GF110.

[Safety review](docs/SAFETY.md) covers bus translation, diagnostic POST mapping, board ROM parsing and the monitor cache. No live DDC, HPD or framebuffer writes.

## v0.3 hardware research
Added a standalone [read-only KMDF PCI probe](kernel/probe/README.md). It is not a WDDM driver, has no INF, and intentionally refuses successful device start. No hardware testing has occurred.

## Status
Firmware-framebuffer display output is written but unproven on hardware. No native mode setting, command submission, shader backend, Vulkan ICD or DXR. A diagnostic package cannot replace a functioning display driver.

## Planned architecture
Our WDDM kernel miniport owns hardware initialization, memory, scheduling, interrupts and submission. Our user-mode Direct3D drivers and Vulkan ICD share a graphics core, compiler and resource manager. DXBC (SM 5.0/5.1), DXIL and SPIR-V are intended inputs; the final output must be GF110 machine code, not DXBC sent directly to silicon.

Targets: D3D11, selected D3D12 workloads, SM 5.1 compatibility, Vulkan, and compute-based ray tracing. Advertise only implemented and validated capabilities; never spoof feature levels or Vulkan versions. Existing hardware limits remain. No dependency on NVIDIA's proprietary Windows driver.

See [design](docs/DESIGN.md), [Vulkan roadmap](docs/VULKAN.md), and [compiler and ray tracing roadmap](docs/COMPILER_RT.md).

## Build portable research core
```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```
This builds host-side research code, not a Windows driver. Kernel development requires WDK and an isolated test installation with recovery access. Do not install experimental miniports on a daily driver.

## License
GPL-3.0. Review compatibility and provenance of any external code before incorporating it.

## Contributors
Seth (SSTGxf): core driver logic. Muse: research, shader rewrites and game testing.
