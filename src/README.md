# src layout

## Architecture change: this is now a kernel driver

The project started as a user-space translation layer. It is now a
kernel-mode WDDM driver that replaces NVIDIA's drivers for the GTX 570.
A user-space layer cannot take over the adapter, only a kernel driver
can, so the architecture changed. See `../README.md` and
`../docs/DESIGN.md` for the full reasoning.

## What is here now

- `fl.cpp` — feature level translation core. The table that maps
  requested D3D12 feature levels to the D3D11 FL 11.0 the hardware runs,
  and the feature support table that says which D3D12 features translate
  cleanly, which are emulated in software, and which are unsupported.
  This is the spec for the kernel implementation. It is plain C++ with
  no Windows or D3D dependency, so it can be unit tested on any
  platform, and it will move into the kernel driver as Phase 2 is built.
  Do not delete it. It is the feature level spec, not dead code.

Future components will live here as they are built:

- `driver.cpp` — kernel driver entry, DxgkDdiAddDevice,
  DxgkDdiStartDevice, and the rest of the WDDM interface. This is
  Phase 1, and it does not exist yet. It needs the Windows Driver Kit
  (WDK) and a separate driver build.
- `shader.cpp` — shader translation, D3D12 shaders (SM 6.x) down to
  SM 5.0 DXBC, including the Fermi typed UAV workarounds.
- `resource.cpp` — resource and memory management in the kernel, GPU
  memory allocation, command buffer submission, and scheduling, with
  the 1.25 GB VRAM budget and mip cap.
- `rt.cpp` — software ray tracing, ray tracing calls translated to
  compute dispatches on the CUDA cores.
- `caps.cpp` — capability and registry reporting, so games that query the
  adapter or read the registry see a consistent story.

Public headers live in `../include/gtx570/`. Only put a declaration in
a public header if a caller outside this library needs it.
