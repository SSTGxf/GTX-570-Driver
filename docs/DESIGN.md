# GTX-570-Driver design

## The idea

This is a kernel-mode graphics driver for the GTX 570, not a user-space layer. Windows loads it in place of NVIDIA's driver, through the Windows Display Driver Model (WDDM). The driver implements the DxgkDdi interface Windows expects, owns the adapter, and presents a D3D12-capable device to the system while translating the work down to what the Fermi hardware actually does (feature level 11.0, Shader Model 5.0).

A user-space layer cannot replace NVIDIA's drivers. It can only sit between the game and the real driver, and the real driver still owns the adapter and reports the real limits. A kernel driver owns the adapter, so it controls what feature level Windows reports, how GPU memory is managed, and how commands reach the hardware. That is why the architecture changed.

```
Game (D3D12, wants FL 12.0 / 11.1 / 11.2)
  |
  v
Windows graphics stack (D3D12 runtime, DXGI)
  |
  v
GTX-570-Driver (kernel mode, WDDM)
  - driver entry and adapter init (DxgkDdiAddDevice, DxgkDdiStartDevice)
  - feature level translation (report FL 12.0 / 11.1 / 11.2, hardware is FL 11.0)
  - shader translation (SM 6.x -> SM 5.0 DXBC)
  - resource and memory management (GPU memory, command buffers, submission)
  - software RT (ray tracing -> compute dispatches)
  - capability and registry reporting
  |
  v
EVGA GTX 570 (Fermi, GF110, 1.25 GB VRAM)
```

## Components

### (a) Driver entry and adapter init

This is Phase 1, and it comes before any translation can run. The driver must implement the WDDM interface Windows expects.

- Driver entry point, registers the driver with the OS.
- `DxgkDdiAddDevice`, creates the adapter object for the 570.
- `DxgkDdiStartDevice`, initialises the adapter, sets up GPU memory, and reports the device to Windows.
- The driver must also implement the rest of the DxgkDdi interface Windows calls during normal operation, including memory management, scheduling, and presentation callbacks. A minimal skeleton that only does init will load but cannot run a game. The full interface is the bulk of the Phase 1 work.

### (b) Feature level translation

The GPU hardware does not report the feature level. The driver and registry keys do. So the driver can report a higher feature level than the hardware supports, and then do the work to make it true in software.

- `gtx570::reported_feature_level()` returns the feature level the driver advertises to the game (FL 12.0 by default, configurable).
- `gtx570::is_feature_supported(feature)` answers whether a given D3D12 feature can be provided by translation, natively, or not at all.
- `gtx570::translate_feature_level(requested)` maps a requested D3D12 feature level to the D3D11 FL 11.0 equivalent the hardware runs.
- Features that map cleanly: most of the D3D11-era API surface, descriptor heaps, root signatures (emulated), and resource barriers (no-ops or simple transitions).
- Features that do not map: anything that needs hardware the 570 lacks. Those are either emulated in software (ray tracing, see below) or reported as unsupported, so the game can fall back.
- The feature level table in `src/fl.cpp` is the spec for this component. It is plain C++ with no Windows dependency, so it can be unit tested, and it moves into the kernel driver as Phase 2 is built.

### (c) Shader translation

D3D12 shaders are SM 6.x (DXIL). Fermi only accepts SM 5.0 DXBC through D3DCompile.

- Translate SM 6.x shaders down to SM 5.0 DXBC. Where a shader uses a feature SM 5.0 lacks, rewrite it to an equivalent SM 5.0 form, or reject it with a clear error.
- Handle typed UAVs Fermi rejects. The known case from the shift engine work: a shader declaring `RWTexture2D<uint2>` (R32G32_UINT typed texture UAV) compiles fine in D3DCompile but the Fermi driver rejects it at creation. The driver rewrites a read-only `RWTexture2D` to a `Texture2D` SRV, or the shader is rewritten to use a `RWByteAddressBuffer` instead.
- Keep the SM 5.0 rules: no dynamic index into a `Texture2D` array (FXC rejects it with X3512), no mesh shaders, no subgroup operations.

### (d) Resource and memory management

The driver owns GPU memory and command submission in the kernel. This is not a translation of D3D12 heaps to D3D11 resources, it is the real memory manager for the adapter.

- Allocate and free GPU memory for buffers, textures, and render targets, inside the 1.25 GB VRAM budget. Large textures get the same mip cap the shift engine uses (skip 1 top mip for large sampled textures on cards at most 1.5 GiB).
- Manage command buffers, submission, and scheduling, so the GPU executes work in order and the driver can track completion.
- Map the D3D12 resource model (committed and placed resources, descriptor heaps, resource states) onto the driver's own allocation and tracking, since there is no D3D11 runtime underneath anymore.

### (e) Software RT

The 570 has no RT cores. Ray tracing is done in software.

- Translate D3D12 ray tracing calls (acceleration structure builds, `DispatchRays`) into compute shader dispatches that run on the 570's CUDA cores.
- This is slow. A full ray traced scene at 1080p is not realistic on Fermi. The point is to let a game that requires RT launch and run, at reduced quality or resolution, instead of refusing to start.
- Acceleration structures are built on the CPU or in compute, and traversal is a compute shader, not fixed function hardware.

### (f) Registry and capability reporting

- The driver reports the spoofed feature level and capabilities through the same paths a real driver would, so games that read the registry or query the adapter see a consistent story.
- Capability queries that the hardware genuinely supports are passed through. Queries for hardware features the 570 lacks are either answered by the software emulation or reported as unsupported, so the game can choose a fallback path.

## Driver signing

Windows will not load an unsigned kernel driver. This is not optional.

- **Development:** test signing. Enable test signing on the test machine (`bcdedit /set testsigning on`), sign the driver with a test certificate, and load it there. Never enable test signing on a daily driver install.
- **Release:** an EV code signing certificate, and the driver submitted to Microsoft for attestation signing or WHQL. Without that, Windows on a normal machine will refuse to load it.
- **Test machine rule:** kernel driver development happens on a dedicated test machine or VM with test signing on. A bug in a kernel driver blue-screens the machine, so the development machine must be one that can be rebooted and re-imaged without losing real work.

## Fermi constraints

These are hard limits of the hardware. The driver works around them, it does not remove them.

- Feature level 11.0 only. No FL 11.1, 11.2, 12.0, or 12.1 in hardware.
- Shader Model 5.0 only. No SM 6.x in hardware.
- No mesh shaders. Meshlets are built on the CPU, as in the shift engine.
- No hardware ray tracing. Software RT only, and slow.
- No typed UAV R32G32_UINT. Fermi rejects it at creation. Rewrite to SRV or `RWByteAddressBuffer`.
- 1.25 GB VRAM. Textures must be mip capped, and the driver must stay inside the budget.
- No async compute on DX11. Compute work serialises on the immediate context.

## Honest limits

- This cannot add hardware features. The 570 still only does what its silicon can do.
- Translation adds some overhead. The goal is to keep it small enough that the game still runs at the performance the card should have had, but a translated call will never be free.
- Software RT is slow. It gets the game working where it would not launch at all, it does not make ray tracing fast on Fermi.
- Performance lives within what the chip can do. A better driver improves efficiency, frame pacing, and compatibility. It does not make old hardware beat new hardware.
- Kernel development is high risk. A bug in a kernel driver does not crash one app, it blue-screens the machine. Development happens on a test machine, never on a daily driver install.
- The timeline is months, not weeks. The WDDM interface alone is a large body of work before any translation runs, and driver signing adds a separate process at the end.
- Some games will still be out of reach, if they genuinely need a hardware feature the 570 lacks and cannot be emulated at a usable speed.

## Layout

- `include/gtx570/` — public headers. `fl.h` is the feature level translation interface, the spec for the kernel implementation.
- `src/` — implementation. `fl.cpp` is the feature level translation core, plain C++ with no Windows dependency. The kernel driver entry, adapter init, and WDDM implementation will live here as they are built.
- `docs/` — design and notes. This file is the architecture overview.
- `CMakeLists.txt` — builds the static library for the translation core. The kernel driver itself needs the Windows Driver Kit (WDK) and a separate driver build, which is not set up yet.
