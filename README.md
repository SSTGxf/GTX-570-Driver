# GTX-570-Driver

A clean-room DirectX 12 to DirectX 11 translation layer for the EVGA GTX 570 (Fermi), so games that check for DX12 can run on a card that only speaks DX11.

## What it is

The GTX 570 is a Fermi card. It tops out at DirectX feature level 11.0 and Shader Model 5.0, with 1.25 GB of VRAM. Plenty of games only need DX11 features under the hood, but refuse to launch because they check for a DX12 context (feature level 12.0, 11.1, or 11.2). This project is the layer that sits between those games and the card, translating the newer calls down to what the 570 actually does, so the game launches and runs at the performance the card should have had.

## What it does

- **Feature level translation.** Reports FL 12.0, 12.1, 11.1, and 11.2 to the game while the hardware is FL 11.0. Maps D3D12 feature queries to their D3D11 equivalents. The GPU hardware does not report the feature level, the driver and registry keys do, so the layer can spoof it and do the translation.
- **Shader translation.** Translates D3D12 shaders (SM 6.x) down to SM 5.0 DXBC the Fermi driver accepts, including working around typed UAV formats Fermi rejects (for example R32G32_UINT).
- **Resource translation.** Maps D3D12 heaps and descriptors to D3D11 resources.
- **Software ray tracing.** Translates ray tracing calls into compute dispatches on the 570's CUDA cores. It is slow, there are no dedicated RT cores, but it lets a game that requires RT launch instead of refusing to run.

## What it is NOT

- It is **not an NVIDIA driver**. It is a clean-room translation layer, written from scratch. It does not contain NVIDIA code and is not affiliated with NVIDIA.
- It is **not a kernel driver**. It runs in user space, between the game and the D3D11 runtime.
- It **adds no hardware features**. The 570 still only does what its silicon can do. Translation removes the API roadblock and cuts overhead, it does not make old hardware beat new hardware.

## Target hardware

- EVGA GTX 570 (Fermi, GF110)
- DirectX feature level 11.0, Shader Model 5.0
- 1.25 GB VRAM
- No mesh shaders, no hardware ray tracing, no typed UAV R32G32_UINT

## How it works, in plain language

A game asks the system "what feature level are you?" Normally the driver answers 11.0 and the game quits if it wanted 12.0. This layer answers 12.0, then takes every DX12 call the game makes and rewrites it into the equivalent DX11 call the 570 understands, in real time. Shaders get compiled down to SM 5.0. Ray tracing gets turned into compute shaders. The goal is to make the 570 good at that translation, so there is no overhead from it, and the game runs at the performance the card should have had.

## Roadmap

- **Phase 0, Fermi audit.** Enumerate every D3D12 feature and shader the layer must translate, and confirm each one compiles to SM 5.0 and runs on the 570.
- **Phase 1, feature level spoofing.** Report FL 12.0, 12.1, 11.1, and 11.2, map feature queries, get a DX12-checking game to pass the version check.
- **Phase 2, shader translation.** D3D12 shaders down to SM 5.0 DXBC, including the Fermi typed UAV workarounds.
- **Phase 3, software RT.** Ray tracing calls translated to compute dispatches.
- **Phase 4, game testing.** Test against real games, starting with Azimuth (the Xbox One compatibility layer), which needs DX12 but only uses DX11 features.

## Status

Skeleton. Not functional yet. The feature level translation core (`include/gtx570/fl.h`, `src/fl.cpp`) is the first piece. The rest is design and scaffolding.

## Who is building it

Seth (SSTGxf) focuses on the core driver logic. Muse handles research, shader rewrites, and game testing. Realistic scope is 6 to 8 weeks of focused work.

## License

GPL-3.0. See [LICENSE](LICENSE).
