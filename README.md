# Ferrox Graphics Driver

Built for forgotten silicon.

Independent Windows graphics driver research for EVGA GTX 570 (GF110/Fermi, 1.25 GB VRAM). The goal is to replace both NVIDIA kernel-mode and user-mode drivers, not wrap them.

## v0.3.1 hardware preparation
Cloud WDK build workflow, portable probe tests and [bring-up gates](docs/BRINGUP.md) added. WDK availability, compilation, signing, packaging and hardware validation remain pending. No installation on a daily-use system.

## v0.3 hardware research
Added an uncompiled [read-only KMDF PCI probe](kernel/probe/README.md). It is not a WDDM driver, has no INF, and intentionally refuses successful device start. No hardware testing has occurred.

## Status
Research and portable prototype only. No WDDM driver, native GPU command submission, shader code generator, Vulkan ICD, or DXR implementation is operational. No installable driver exists yet.

## Architecture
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
