# Independent graphics stack

Windows graphics runtime -> our D3D11/D3D12 user-mode driver; Vulkan loader -> our Vulkan ICD. Both use a shared graphics core and compiler. Our WDDM kernel miniport submits native commands to GF110. No NVIDIA proprietary driver in the final stack.

## Boundaries
- kernel/: WDK miniport, adapter lifecycle, MMIO, interrupt handling, DMA isolation, GPU virtual/physical memory, scheduling, reset and display.
- usermode/: API-specific objects, validation, pipeline state, descriptors and presentation.
- compiler/: DXBC, DXIL and SPIR-V frontends, typed IR, legalization, allocation, GF110 encoding and cache.
- raytracing/: compute BVH construction/traversal, intersections and dispatch.
- hardware/: verified register and command definitions with provenance.
- src/fl.cpp: portable capability planning, not a driver interface.

## Hardware bring-up gates
1. Document PCI IDs, BARs, firmware dependencies, register provenance and reset behavior. Avoid undocumented writes until understood.
2. WDK build and isolated adapter enumeration; implement PnP/power and failure cleanup.
3. Verify memory mapping, DMA bounds and interrupt handling; test reset and timeout recovery.
4. Submit a bounded command and verify a fence; execute a trivial native compute program.
5. Render a triangle; then textures, depth, blending and presentation.
6. Build D3D11 and Vulkan subsets; add SM 5.1 and selected D3D12 workloads with independent tests.
7. Add software ray tracing, then investigate full API semantics.

## Capability policy
Hardware FL 11_0 and SM 5.0 describe the original hardware/driver baseline, not functionality already implemented here. Never advertise a feature until all required semantics are implemented and verified. FL 11_2 is not a Direct3D feature level. Resource barriers are not generally no-ops; track visibility and ordering. ROVs cannot be assumed equivalent to atomics. DXIL is not the only D3D12 shader format. No registry spoofing.

## Memory
Track allocation bounds, residency, alignment, synchronization and eviction. Budget display and firmware allocations as well as application allocations. Preserve resource contents and semantics across paging. Optional game-specific mip reduction must be opt-in, not default API behavior.

## Testing
Portable tests are not hardware validation. Compare reference shader outputs, guard DMA and command validation, run reset/recovery tests on isolated hardware, and collect API conformance results before exposure. No kernel binary is currently built.
