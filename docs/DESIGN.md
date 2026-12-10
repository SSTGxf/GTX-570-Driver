# GTX-570-Driver design

## The idea

The layer sits between the game (which speaks D3D12) and the hardware (which speaks D3D11 at feature level 11.0). The game calls D3D12. The layer translates each call to the equivalent D3D11 call, and the Fermi driver executes it. The game never sees the 570's real limits, and the 570 never sees a call it cannot execute.

```
Game (D3D12, wants FL 12.0 / 11.1 / 11.2)
  |
  v
GTX-570-Driver translation layer
  - feature level translation
  - shader translation (SM 6.x -> SM 5.0 DXBC)
  - resource translation (heaps/descriptors -> D3D11 resources)
  - software RT (ray tracing -> compute dispatches)
  - capability and registry reporting
  |
  v
D3D11 runtime, feature level 11.0
  |
  v
EVGA GTX 570 (Fermi, GF110, 1.25 GB VRAM)
```

## Components

### (a) Feature level translation

The GPU hardware does not report the feature level. The driver and registry keys do. So the layer can report a higher feature level than the hardware supports, and then do the work to make it true in software.

- `gtx570::reported_feature_level()` returns the feature level the layer advertises to the game (FL 12.0 by default, configurable).
- `gtx570::is_feature_supported(feature)` answers whether a given D3D12 feature can be provided by translation, natively, or not at all.
- `gtx570::translate_feature_level(requested)` maps a requested D3D12 feature level to the D3D11 FL 11.0 equivalent the hardware runs.
- Features that map cleanly: most of the D3D11-era API surface, descriptor heaps, root signatures (emulated), and resource barriers (no-ops or simple transitions).
- Features that do not map: anything that needs hardware the 570 lacks. Those are either emulated in software (ray tracing, see below) or reported as unsupported, so the game can fall back.

### (b) Shader translation

D3D12 shaders are SM 6.x (DXIL). Fermi only accepts SM 5.0 DXBC through D3DCompile.

- Translate SM 6.x shaders down to SM 5.0 DXBC. Where a shader uses a feature SM 5.0 lacks, rewrite it to an equivalent SM 5.0 form, or reject it with a clear error.
- Handle typed UAVs Fermi rejects. The known case from the shift engine work: a shader declaring `RWTexture2D<uint2>` (R32G32_UINT typed texture UAV) compiles fine in D3DCompile but the Fermi driver rejects it at creation. The layer rewrites a read-only `RWTexture2D` to a `Texture2D` SRV, or the shader is rewritten to use a `RWByteAddressBuffer` instead.
- Keep the SM 5.0 rules: no dynamic index into a `Texture2D` array (FXC rejects it with X3512), no mesh shaders, no subgroup operations.

### (c) Resource translation

D3D12 has heaps, descriptor tables, and explicit resource states. D3D11 has a simpler model.

- Map D3D12 committed and placed resources to D3D11 buffers and textures, respecting the 1.25 GB VRAM budget. Large textures get the same mip cap the shift engine uses (skip 1 top mip for large sampled textures on cards at most 1.5 GiB).
- Map descriptor heaps to D3D11 shader resource views, unordered access views, constant buffer views, and samplers.
- Map resource barriers to D3D11 implicit transitions, which are mostly no-ops on the immediate context.

### (d) Software RT

The 570 has no RT cores. Ray tracing is done in software.

- Translate D3D12 ray tracing calls (acceleration structure builds, `DispatchRays`) into compute shader dispatches that run on the 570's CUDA cores.
- This is slow. A full ray traced scene at 1080p is not realistic on Fermi. The point is to let a game that requires RT launch and run, at reduced quality or resolution, instead of refusing to start.
- Acceleration structures are built on the CPU or in compute, and traversal is a compute shader, not fixed function hardware.

### (e) Registry and capability reporting

- The layer reports the spoofed feature level and capabilities through the same paths a real driver would, so games that read the registry or query the adapter see a consistent story.
- Capability queries that the hardware genuinely supports are passed through. Queries for hardware features the 570 lacks are either answered by the software emulation or reported as unsupported, so the game can choose a fallback path.

## Fermi constraints

These are hard limits of the hardware. The layer works around them, it does not remove them.

- Feature level 11.0 only. No FL 11.1, 11.2, 12.0, or 12.1 in hardware.
- Shader Model 5.0 only. No SM 6.x in hardware.
- No mesh shaders. Meshlets are built on the CPU, as in the shift engine.
- No hardware ray tracing. Software RT only, and slow.
- No typed UAV R32G32_UINT. Fermi rejects it at creation. Rewrite to SRV or `RWByteAddressBuffer`.
- 1.25 GB VRAM. Textures must be mip capped, and the layer must stay inside the budget.
- No async compute on DX11. Compute work serialises on the immediate context.

## Honest limits

- This cannot add hardware features. The 570 still only does what its silicon can do.
- Translation adds some overhead. The goal is to keep it small enough that the game still runs at the performance the card should have had, but a translated call will never be free.
- Software RT is slow. It gets the game working where it would not launch at all, it does not make ray tracing fast on Fermi.
- Performance lives within what the chip can do. A better driver improves efficiency, frame pacing, and compatibility. It does not make old hardware beat new hardware.
- Some games will still be out of reach, if they genuinely need a hardware feature the 570 lacks and cannot be emulated at a usable speed.

## Layout

- `include/gtx570/` — public headers. `fl.h` is the feature level translation interface.
- `src/` — implementation. `fl.cpp` is the feature level translation core. Shader, resource, and RT components will live here as they are built.
- `docs/` — design and notes. This file is the architecture overview.
- `CMakeLists.txt` — builds the static library. C++20, Windows target.
