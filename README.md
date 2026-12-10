# GTX-570-Driver

A clean-room kernel-mode graphics driver for the EVGA GTX 570 (Fermi), so games that check for DX12 can run on a card that only speaks DX11. It replaces NVIDIA's drivers for the 570.

## What it is

The GTX 570 is a Fermi card. It tops out at DirectX feature level 11.0 and Shader Model 5.0, with 1.25 GB of VRAM. Plenty of games only need DX11 features under the hood, but refuse to launch because they check for a DX12 context (feature level 12.0, 11.1, or 11.2). This project is a kernel-mode driver that Windows loads instead of NVIDIA's driver. It implements the Windows Display Driver Model (WDDM) interface, presents a D3D12-capable device to the system, and translates the newer calls down to what the 570 actually does, so the game launches and runs at the performance the card should have had.

To replace NVIDIA's drivers it has to live in the kernel. A user-space layer cannot take over the adapter, it can only sit between the game and the real driver. A kernel driver owns the adapter, so it controls what feature level Windows reports, how GPU memory is managed, and how commands reach the hardware.

## What it does

- **Feature level translation.** Reports FL 12.0, 12.1, 11.1, and 11.2 to the game while the hardware is FL 11.0. Maps D3D12 feature queries to their D3D11 equivalents. The GPU hardware does not report the feature level, the driver and registry keys do, so the driver can spoof it and do the translation.
- **Shader translation.** Translates D3D12 shaders (SM 6.x) down to SM 5.0 DXBC the Fermi hardware accepts, including working around typed UAV formats Fermi rejects (for example R32G32_UINT).
- **Resource and memory management.** Owns GPU memory allocation, command buffer submission, and resource mapping in the kernel, with the 1.25 GB VRAM budget and mip cap.
- **Software ray tracing.** Translates ray tracing calls into compute dispatches on the 570's CUDA cores. It is slow, there are no dedicated RT cores, but it lets a game that requires RT launch instead of refusing to run.

## What it is NOT

- It is **not an NVIDIA driver**. It is a clean-room kernel driver, written from scratch. It does not contain NVIDIA code and is not affiliated with NVIDIA.
- It **is a kernel driver**. It implements the WDDM interface (DxgkDdi) and Windows loads it in place of NVIDIA's driver for the GTX 570. This is the only way to actually replace NVIDIA's drivers.
- It **adds no hardware features**. The 570 still only does what its silicon can do. Translation removes the API roadblock and cuts overhead, it does not make old hardware beat new hardware.

## Target hardware

- EVGA GTX 570 (Fermi, GF110)
- DirectX feature level 11.0, Shader Model 5.0
- 1.25 GB VRAM
- No mesh shaders, no hardware ray tracing, no typed UAV R32G32_UINT

## How it works, in plain language

Windows loads a kernel graphics driver for each GPU, and that driver is what answers the system's questions about the card. Normally NVIDIA's driver answers 11.0 and a game that wanted 12.0 quits. This driver answers 12.0, because it implements the WDDM interface Windows expects (driver entry, adapter init, memory management, command submission), and then it takes every newer call and rewrites it into the equivalent FL 11.0 work the 570 understands, in real time. Shaders get compiled down to SM 5.0. Ray tracing gets turned into compute shaders. The goal is to make the 570 good at that translation, so there is no overhead from it, and the game runs at the performance the card should have had.

## The honest scope

A kernel driver is a much bigger job than a user-space layer, and the risks are real.

- **Driver signing.** Windows will not load an unsigned kernel driver. Development uses test signing, release needs an EV code signing certificate.
- **Kernel-mode development.** A bug in a kernel driver does not crash one app, it blue-screens the machine. Development happens on a test machine, never on a daily driver install.
- **WDDM interface.** The driver must implement the full DxgkDdi interface Windows expects, adapter init, memory management, scheduling, and presentation, before any translation can run.
- **Realistic scope is longer than a user-space layer.** The earlier 6 to 8 week estimate was for a translation layer. A kernel driver is a multi-month project. The phases below are the plan, and the timeline is measured in months, not weeks.

## Roadmap

- **Phase 0, Fermi audit and WDDM research.** Enumerate every D3D12 feature and shader the driver must translate, confirm each one compiles to SM 5.0 and runs on the 570, and map out the WDDM DxgkDdi functions the driver must implement.
- **Phase 1, minimal kernel driver skeleton.** Driver entry, DxgkDdiAddDevice, basic adapter init. Get Windows to load the driver for the 570 and report the adapter, before any translation runs.
- **Phase 2, feature level translation in the kernel driver.** Report FL 12.0, 12.1, 11.1, and 11.2, map feature queries, get a DX12-checking game to pass the version check.
- **Phase 3, shader translation.** D3D12 shaders down to SM 5.0 DXBC, including the Fermi typed UAV workarounds.
- **Phase 4, software RT.** Ray tracing calls translated to compute dispatches.
- **Phase 5, game testing.** Test against real games, starting with Azimuth (the Xbox One compatibility layer), which needs DX12 but only uses DX11 features.

## Status

Architecture changed to a kernel driver. The skeleton is being reworked. The feature level translation core (`include/gtx570/fl.h`, `src/fl.cpp`) is the spec for the kernel implementation, it is plain C++ with no Windows dependency so it can be unit tested, and it will move into the kernel driver as Phase 2 is built. The WDDM driver entry and adapter init (Phase 1) do not exist yet.

## Who is building it

Seth (SSTGxf) focuses on the core driver logic. Muse handles research, shader rewrites, and game testing.

## License

GPL-3.0. See [LICENSE](LICENSE).
