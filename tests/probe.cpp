#include "gtx570/gf110_probe.h"
int main() {
    if (!ferrox_pci_match(0x10de,0x1081,3) || !ferrox_pci_match(0x10de,0x1086,3)) return 1;
    if (ferrox_pci_match(0x1002,0x1081,3) || ferrox_pci_match(0x10de,0x1080,3) ||
        ferrox_pci_match(0x10de,0x1081,4)) return 2;
    if (!ferrox_boot0_match(0x0c8000a1u) || ferrox_boot0_match(0) ||
        ferrox_boot0_match(0xffffffffu) || ferrox_boot0_match(0x0c0000a1u)) return 3;
    return 0;
}
