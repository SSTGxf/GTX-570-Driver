#include "gtx570/gf110_probe.h"
int main() {
    if (!ferrox_pci_match(0x10de,0x1081,3) || !ferrox_pci_match(0x10de,0x1086,3)) return 1;
    if (ferrox_pci_match(0x1002,0x1081,3) || ferrox_pci_match(0x10de,0x1080,3) ||
        ferrox_pci_match(0x10de,0x1081,4)) return 2;
    if (!ferrox_boot0_match(0x0c8000a1u) || ferrox_boot0_match(0) ||
        ferrox_boot0_match(0xffffffffu) || ferrox_boot0_match(0x0c0000a1u)) return 3;
    if (!ferrox_bar0(0xf0000000,0xf0000000,0x1000000) ||
        !ferrox_bar0(0xfffff000,0xfffff000,4096)) return 4;
    for (unsigned flags=1; flags<4096; ++flags)
        if (ferrox_bar0(0xf0000000|flags,0xf0000000,4096)) return 5;
    if (ferrox_bar0(0,0,4096) || ferrox_bar0(4096,4096,4095) ||
        ferrox_bar0(4096,0x100001000ull,4096) || ferrox_bar0(4096,4096,8192) ||
        ferrox_bar0(0xfffff000,0xfffff000,8192)) return 6;
    return 0;
}
