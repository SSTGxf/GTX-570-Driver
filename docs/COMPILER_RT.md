# Shared compiler and software ray tracing

## Compiler
DXBC SM 5.0/5.1, DXIL and SPIR-V -> typed IR -> validation/legalization -> register allocation and scheduling -> GF110 instruction encoding. Start with scalar arithmetic, buffer load/store and control flow. Establish instruction encoding from documented or independently verified sources; use CPU reference outputs and hardware differential tests.

SM 5.1 priorities: register-space flattening, bounded resource arrays, dynamic indexing analysis, resource format lowering. Reject unsupported semantics. Typed UAV conversion requires preserving aliasing, writes, layout and atomics. Wave operations need precise lane semantics; shared memory is not a universal substitute.

## Ray tracing
Start with a CPU reference BVH and ray/triangle intersection. Port bounded traversal to native compute after GPU dispatch works. Test hits, misses, degenerate triangles, transforms and stack overflow handling. Add acceleration structure memory budgeting and updates.

DXR and Vulkan RT require more than intersection: shader tables, payloads, shader stages, acceleration structures, dispatch and synchronization semantics. Do not expose RT tiers or extensions before implementation and validation. Reduced resolution is an explicit application/compatibility choice. Real-time performance on 1.25 GB Fermi is unproven.
