# Vulkan on Fermi

Goal: an independent Windows Vulkan ICD backed by our own WDDM miniport and GF110 compiler. No NVIDIA driver dependency, no fabricated Vulkan device capability or version.

## Stages
1. Audit Vulkan 1.0 mandatory features against GF110 and record exact limits and unsupported operations.
2. Implement loader negotiation and instance/device enumeration only after a real backend exists; keep experimental discovery distinct from usable device advertisement.
3. Implement memory allocation, buffers, command recording, fences and compute pipelines; compile validated SPIR-V into the shared IR.
4. Render a triangle, then images, samplers, render passes, descriptor sets, queue synchronization and Win32 presentation.
5. Test required formats, resource limits, memory visibility, robust access where required, and shader semantics with Vulkan CTS. Do not claim conformance without the required process.
6. Investigate 1.1+ and application-specific requirements after 1.0 baseline; extensions are opt-in only when implemented.

## Descriptor compatibility
Investigate bounded slot allocation and static descriptor lowering. Dynamic indexing may require control-flow lowering or resource-table strategies, subject to hardware limits and semantics. Reject unsupported shaders rather than silently miscompile. Bindless access, descriptor indexing, atomics and memory model requirements need independent feasibility tests.

## Targets
Azimuth, Pinyon Shift, DXVK and emulators are prospective workloads, not supported applications. Record their required Vulkan versions/extensions before promising compatibility. Software Vulkan ray tracing is a separate future effort.
