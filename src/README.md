# src layout

This is where the translation layer implementation lives.

- `fl.cpp` — feature level translation core. The table that maps
  requested D3D12 feature levels to the D3D11 FL 11.0 the hardware runs,
  and the feature support table that says which D3D12 features translate
  cleanly, which are emulated in software, and which are unsupported.
  This is the first piece and it is done.

Future components will live here as they are built:

- `shader.cpp` — shader translation, D3D12 shaders (SM 6.x) down to
  SM 5.0 DXBC, including the Fermi typed UAV workarounds.
- `resource.cpp` — resource translation, D3D12 heaps and descriptors to
  D3D11 resources, with the 1.25 GB VRAM budget and mip cap.
- `rt.cpp` — software ray tracing, ray tracing calls translated to
  compute dispatches on the CUDA cores.
- `caps.cpp` — capability and registry reporting, so games that query the
  adapter or read the registry see a consistent story.

Public headers live in `../include/gtx570/`. Only put a declaration in
a public header if a caller outside this library needs it.
