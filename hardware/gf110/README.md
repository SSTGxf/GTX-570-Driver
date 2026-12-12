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

### Display provenance for 0.4.2 and 0.4.3

- [Microsoft POST handoff](https://learn.microsoft.com/windows-hardware/drivers/display/plug-and-play--pnp--start-and-stop-cases) and WDK d3dkmdt.h define the physical address, pitch, mode and target fields. No assumption about VRAM size or BAR number is taken from the mode.
- [NVIDIA public DCB 4.x specification](https://nvidia.github.io/open-gpu-doc/DCB/DCB-4.x-Specification.html) supplies table headers, offsets, output types, head masks, connector indices, CCB port methods and connector codes. The parser limits itself to DCB/CCB/connector 4.0. Code 0x60 is deliberately excluded because its legacy interpretation varies. No vendor driver or proprietary library is needed.
- [Nouveau chipset table](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/engine/device/base.c) associates NVC8 with GT215 display and G94 I2C. Compare [DCB](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/subdev/bios/dcb.c) for the ROM pointer at 0x36, [connector tables](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/subdev/bios/conn.c) and [output routing](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/engine/disp/outp.c) for connector, HPD GPIO and bus relationships. No register sequences imported.
- EDID 1.x and CTA timing fields were cross-checked with [DRM EDID decoding](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/drm_edid.c). The repository fixtures are synthetic. Six Linux v6.1 generic EDIDs were also checked separately and are not redistributed.
