# Kernel development

v0.3 adds a standalone experimental read-only KMDF PCI probe in probe/. It is not the final WDDM driver and is not packaged for installation. The separate display/ project builds a WDDM display-only diagnostic. See probe/README.md and docs/DESIGN.md. No NVIDIA proprietary driver is required by the probe itself.
