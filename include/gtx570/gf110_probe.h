#pragma once
/* Shared, portable identification checks. No hardware access here. */
#define FERROX_VENDOR 0x10deu
#define FERROX_DEVICE_570 0x1081u
#define FERROX_DEVICE_570_ALT 0x1086u
#define FERROX_GF110_CHIPSET 0xc8u
#define FERROX_PMC_BOOT0 0u
static __inline int ferrox_pci_match(unsigned vendor, unsigned device, unsigned base_class) {
    return vendor == FERROX_VENDOR && (device == FERROX_DEVICE_570 ||
        device == FERROX_DEVICE_570_ALT) && base_class == 3u;
}
static __inline int ferrox_boot0_match(unsigned value) {
    return value != 0u && value != 0xffffffffu &&
        ((value >> 20) & 0x1ffu) == FERROX_GF110_CHIPSET;
}

/* Restrict diagnostics to identity-mapped, non-prefetchable 32-bit BAR0. */
static __inline int ferrox_bar0(unsigned bar, unsigned long long start, unsigned length) {
    return bar != 0 && !(bar & 4095u) && start == bar &&
        length >= 4096u && !(length & (length - 1u)) &&
        !(bar & (length - 1u)) && length - 1u <= 0xffffffffu - bar;
}
