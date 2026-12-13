# Native WDDM fixed display candidate
This file is compiled using the WDK but deliberately not linked into the diagnostic SYS. No hardware writes can be reached through its current miniport entrypoints.

- FerroxInspectQualifiedVidPn uses actual DXGK interfaces, topology path count and acquired path/source/target mode objects. It accepts empty topology or one matching independently qualified fixed path, checks pinned modes, transforms, format, active size, total timing, pixel rate, and releases acquired mode objects/sets. It does not implement mode-set creation, cofunctional enumeration or a live CommitVidPn callback.
- FerroxMapQualifiedPost validates resource containment and the identity, POST, route, timing and lab gates before writable uncached mapping. Requires actual linear firmware scanout, ownership and cache-policy review, and removal of the earlier read-only mapping. No assumption that a secondary GPU has POST state.
- FerroxPresentQualified uses real MDL locking, bounded rectangle capture, synchronous shadow processing and a complete active-row MMIO flush. No GPU DMA or retained OS source pointer. Requires all display gates, serialized ownership and proven source-buffer contract. No rotation or scaling. Whole-frame writes are deliberately correctness-first and could be slow.
- The reset latch prevents new accesses and checks each row but does NOT guarantee concurrent reset quiescence or surprise-removal safety. A partial frame is possible if reset arrives mid-copy. The future owner must close admission and establish a full quiescence protocol before enabling writes; the current diagnostic does not call any of these routines.

References: Microsoft VidPN object contracts, pinned source/target mode acquisition, PresentDisplayOnly, MmProbeAndLockPages, MmGetSystemAddressForMdlSafe, MmMapIoSpaceEx, WRITE_REGISTER_BUFFER_ULONG.
https://learn.microsoft.com/windows-hardware/drivers/display/vidpn-objects-and-interfaces
https://learn.microsoft.com/windows-hardware/drivers/ddi/d3dkmddi/nc-d3dkmddi-dxgkddi_presentdisplayonly
https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-mmprobeandlockpages

Remaining: real GF110 cold head/encoder initialization, connector-to-head proof, pad ownership, native power/reset, safe handoff, creation/assignment of source and target mode sets and the live DDI wiring. The code cannot honestly be called a functioning display driver until those are implemented and exercised in a controlled lab.

### Fixed-mode set helpers
`FerroxAssignFixedSource` and `FerroxAssignFixedTarget` create and assign one mode set using the WDDM interfaces, preserving OS-generated mode IDs and releasing untransferred objects. They require a pre-qualified fixed path and exact bounded rational timing. They must only be invoked for a non-pivot, unpinned mode set from a future cofunctional enumerator. This does not add topology creation, live CommitVidPn, scanout programming or hardware authorization. References: https://learn.microsoft.com/windows-hardware/drivers/display/enumerating-cofunctional-vidpn-source-and-target-modes and https://learn.microsoft.com/windows-hardware/drivers/ddi/d3dkmddi/nc-d3dkmddi-dxgkddi_vidpn_assignsourcemodeset .

## v0.5.1 candidates
`FerroxEnumerateFixedModes` handles the qualified single-path case and updates unpinned, non-pivot modes and identity transform support. `FerroxCommitFixedSession` inspects pinned OS modes before committing the CPU shadow state. Both remain compile-only; no operational callback or physical scanout is enabled. Assignment failure cleanup distinguishes invalid inputs from OS-consumed mode sets. See [v0.5.1](V051.md) for open constraints.

## v0.5.2
Single-path recommendation and pinning plus a native scanout owner candidate now connect mapping, CPU shadow, commit, visibility, present and teardown. The owner is not yet wired to live DDIs, and external reset/removal synchronization and qualification remain mandatory. See [V052](V052.md).
