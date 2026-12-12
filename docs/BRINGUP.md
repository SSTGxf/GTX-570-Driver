# Ferrox v0.3.1 hardware readiness checklist

This is a research milestone, not an installable display driver. No physical GPU is needed for the portable tests or cloud compilation.

## Gates before physical testing
- [ ] Review PCI IDs against PCI ID database and actual target hardware.
- [ ] Verify PMC BOOT0 register offset and chipset field against public documentation and independent source review.
- [ ] Review resource ownership, BAR alignment and D0 power assumptions.
- [ ] Hosted WDK build green; archive compiler output and SYS hash.
- [ ] Portable tests green.
- [ ] Review dedicated test package, INF, signing and device binding strategy with a Windows driver developer.
- [ ] Dedicated Windows test installation, secondary display adapter, recovery media and kernel debugger available.
- [ ] Explicitly approve physical test only after above gates.

## Safety and recovery
No INF or install script is shipped intentionally. The KMDF probe is not a WDDM driver. It deliberately fails start after a bounded read; do not install it on a production GPU or daily-use system. No registry edits, disabling security features, or driver replacement should occur during software-only preparation. Before a future installation, record the original driver package and device instance, back up the isolated installation, verify debugger and recovery boot, and rehearse restoration. If the probe fails, stop and recover the original driver on the test installation; do not retry automatically.

## Expected diagnostics
PCI vendor/device, verified BAR0, PMC BOOT0 and decoded chipset. Success means a matching read only; device start failure is expected. No rendering, DMA, engine reset or register writes.
