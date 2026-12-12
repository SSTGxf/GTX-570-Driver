# v0.3 experimental hardware probe

This is a KMDF PCI function-driver experiment, **not a WDDM display miniport**. It is intentionally not an installable package. No INF is shipped: do not bind it to a production display adapter. The probe is a stepping stone toward a separate WDDM miniport.

It queries the PCI bus interface, checks GTX 570 device IDs 1081/1086 and display class, matches the raw BAR0 address to its translated resource, and maps one page read-only in D0. It reads only PMC BOOT0, logs the GF110 chipset ID, unmaps the page and deliberately refuses successful device start. No register writes, DMA, interrupts, IOCTLs, firmware changes or GPU command execution.

## Build (isolated Windows development machine only)
Install matching Visual Studio, Windows SDK and WDK; use an x64 developer command prompt:
```
msbuild kernel\probe\gtx570-probe.vcxproj /p:Configuration=Debug /p:Platform=x64
```
This project is uncompiled as of this commit. Resolve WDK build errors before considering any device binding. Do not install on a daily-use system. Future test package and recovery plan require a separate review. A successful probe would not prove rendering or WDDM compliance.

## Sources
- https://learn.microsoft.com/en-us/windows-hardware/drivers/wdf/raw-and-translated-resources
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/accessing-device-configuration-space
- https://envytools.readthedocs.io/en/latest/hw/bus/pmc.html
- https://envytools.readthedocs.io/en/latest/hw/pciid.html
