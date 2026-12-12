# GF110 research ledger

Candidate definitions in include/gtx570/gf110_probe.h are derived from the existing probe and remain subject to independent review.

| Item | Candidate | Review source |
|---|---|---|
| PCI vendor | 10de | PCI ID database |
| GTX 570 device IDs | 1081, 1086 | PCI ID database |
| PMC BOOT0 | offset 0 | EnvyTools PMC documentation |
| Chipset field | bits 28:20, expected c8 | EnvyTools / Nouveau chipset identification |

References: https://pci-ids.ucw.cz/ and https://envytools.readthedocs.io/en/latest/hw/bus/pmc.html . These are research pointers, not a claim of hardware validation. PFIFO, PGRAPH, PFB, MMU, PCOPY, PDISP and firmware sequences remain unverified. Do not add guessed register writes.

### Source review for the display diagnostic

- [pci.ids](https://github.com/pciutils/pciids/blob/master/pci.ids) lists 10de:1081 and 1086 as GTX 570 and Rev. 2. Require a display-class type-zero PCI header with memory decoding enabled.
- [EnvyTools PMC XML](https://github.com/envytools/envytools/blob/master/rnndb/bus/pmc.xml) specifies the NV10+ 32-bit ID at offset zero and CHIPSET bits 20 through 28. [Nouveau device detection](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/engine/device/base.c) reads offset zero, masks 0x1ff00000 and maps 0x0c8 to GF110.
- [Mesa nvc0 screen](https://gitlab.freedesktop.org/mesa/mesa/-/blob/main/src/gallium/drivers/nouveau/nvc0/nvc0_screen.c) illustrates chipset-dependent compiler selection. No ISA encodings, initialization sequences or implementation code imported. These checks establish source agreement only.
