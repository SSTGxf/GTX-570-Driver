# GF110 research ledger

Candidate definitions in include/gtx570/gf110_probe.h are derived from the existing probe and remain subject to independent review.

| Item | Candidate | Review source |
|---|---|---|
| PCI vendor | 10de | PCI ID database |
| GTX 570 device IDs | 1081, 1086 | PCI ID database |
| PMC BOOT0 | offset 0 | EnvyTools PMC documentation |
| Chipset field | bits 28:20, expected c8 | EnvyTools / Nouveau chipset identification |

References: https://pci-ids.ucw.cz/ and https://envytools.readthedocs.io/en/latest/hw/bus/pmc.html . These are research pointers, not a claim of hardware validation. PFIFO, PGRAPH, PFB, MMU, PCOPY, PDISP and firmware sequences remain unverified. Do not add guessed register writes.
