# Display development branch (0.4.5–0.4.7 development candidates, not releases)
Integrated with v0.4.4 monitor transport. Hardware GPIO and I2C callbacks remain disabled; no active path is enabled.

## 0.4.5
Fixed-mode path policy requires independently verified connector-to-scanout association, validated POST mapping and monitor timing. Supports one source and one target, identity transforms only. IsSupportedVidPn accepts the null desired VidPN; nonempty VidPN negotiation, mode-set acquisition/release, commit, visibility and hardware capability DDIs remain blocked. A firmware target ID alone is not evidence of a DCB connector route.

## 0.4.6
Resident CPU shadow-buffer batch presentation validates the whole batch before any write, executes overlapping moves in safe order before dirty copies and bounds the operation count. The DDI validates its envelope then refuses operation. No user pointer dereference, writable MMIO, MDL capture or live presentation. A later implementation must snapshot and validate OS rectangles, pin the source, maintain a shadow initialized from verified scanout, and copy validated updates to a writable mapping using appropriate MMIO semantics.

## 0.4.7
Reset requests latch a nonpaged atomic quarantine, without MMIO or waiting. A subsequent start on the same context is refused. Normal stop/remove still clean up. This is not a GPU reset or crash-display implementation; the diagnostic start still deliberately fails. Before enabling writes, implement admission/quiescence across reset and present, actual scanout disable/restore, power and reset sequences, ownership handoff, surprise removal, crash display and isolated Driver Verifier testing. No install or hardware test is authorized by this branch.

References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/display/vidpn-objects-and-interfaces
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmddi/nc-d3dkmddi_dxgkddi_presentdisplayonly
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/dispmprt/nc-dispmprt-dxgkddi_reset_device
