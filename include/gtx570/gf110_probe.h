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

/* PCI conventional configuration space, Type 0 header. Require a complete,
 * well-formed capability chain with exactly one PM capability in D0. */
static __inline int ferrox_d0(const unsigned char *config, unsigned size, unsigned next)
{
    unsigned long long visited = 0;
    unsigned pm = 0;
    if (!config || size != 256) return 0;
    while (next) {
        unsigned long long bit;
        if (next < 64 || next > 252 || (next & 3u)) return 0;
        bit = 1ull << (next / 4);
        if (visited & bit) return 0;
        visited |= bit;
        if (config[next] == 1) {
            if (pm || next > 248 || (config[next + 4] & 3u)) return 0;
            pm = next;
        }
        next = config[next + 1];
    }
    return pm && !(visited & (1ull << (pm / 4 + 1)));
}

typedef struct {
    unsigned long long start;
    unsigned length;
    int registers;
    int framebuffer;
} FERROX_RANGE;

#define FERROX_MAX_RANGES 16u
#define FERROX_PA_MAX 0x7fffffffffffffffull

static __inline int ferrox_range_valid(unsigned long long start, unsigned length)
{
    return start && !(start & 4095u) && length >= 4096u &&
        start <= FERROX_PA_MAX - (length - 1u);
}

/* bar is a PCI address. cpu is the bus driver's translation of its first
 * page. Require one whole assigned range beginning there, with no aliases. */
static __inline const FERROX_RANGE *ferrox_bar0(unsigned bar, unsigned long long cpu,
    const FERROX_RANGE *ranges, unsigned count)
{
    const FERROX_RANGE *match = 0;
    unsigned i;
    if (!ranges || count > FERROX_MAX_RANGES || !bar || (bar & 4095u)) return 0;
    for (i = 0; i < count; ++i) {
        const FERROX_RANGE *r = &ranges[i];
        unsigned j;
        if (!ferrox_range_valid(r->start, r->length)) return 0;
        for (j = 0; j < i; ++j) {
            if (r->start < ranges[j].start + ranges[j].length &&
                ranges[j].start < r->start + r->length) return 0;
        }
        if (r->start == cpu) {
            if (!r->registers || (r->length & (r->length - 1u)) ||
                (bar & (r->length - 1u)) || r->length - 1u > 0xffffffffu - bar)
                return 0;
            match = r;
        }
    }
    return match;
}
