#pragma once
#include "edid.h"
#include "gf110_probe.h"

#define FX_OUTPUT_LIMIT 8u
typedef enum { FxUnobserved, FxDisconnected, FxConnected } FX_LINK;
typedef enum { FxOther, FxVga, FxDvi, FxHdmi, FxDp } FX_CONNECTOR;
typedef struct {
    unsigned id, headMask, port, access, routes;
    FX_CONNECTOR connector;
    unsigned bus, speed, hybrid, hpdMask, gpio, activeHigh, hpdValid;
} FX_TARGET;

typedef struct {
    FX_LINK link;
    unsigned bytes;
    unsigned char raw[FX_EDID_LIMIT];
} FX_MONITOR;

typedef struct {
    unsigned count;
    FX_TARGET targets[FX_OUTPUT_LIMIT];
    FX_MONITOR monitors[FX_OUTPUT_LIMIT];
    /* POST metadata describes a possible source, never a confirmed path. */
    unsigned sourceWidth, sourceHeight, firmwareTarget;
} FX_TOPOLOGY;

static __inline FX_TARGET *fx_target(FX_TOPOLOGY *t, unsigned id)
{
    unsigned i;
    for (i = 0; i < t->count; ++i)
        if (t->targets[i].id == id) return &t->targets[i];
    return NULL;
}

static __inline FX_MONITOR *fx_monitor(FX_TOPOLOGY *t, unsigned id)
{
    FX_TARGET *target = fx_target(t, id);
    return target ? &t->monitors[target - t->targets] : NULL;
}

/* Supply only a fresh HPD/DDC observation from a verified output. Discard
 * stale bytes even on malformed EDID or an inconclusive refresh. */
static __inline int fx_observe(FX_MONITOR *m, FX_LINK state,
    const unsigned char *edid, unsigned bytes, FX_EDID *scratch)
{
    if (!m) return 0;
    memset(m, 0, sizeof(*m));
    if (state != FxConnected && state != FxDisconnected && state != FxUnobserved) return 0;
    if (bytes || edid) {
        if (state != FxConnected || !fx_parse_edid(scratch, edid, bytes)) return 0;
        memcpy(m->raw, edid, bytes);
        m->bytes = bytes;
    }
    m->link = state;
    return 1;
}

static __inline int fx_read_descriptor(const FX_MONITOR *m, unsigned offset,
    unsigned length, void *buffer)
{
    if (!m || m->link != FxConnected || !buffer || !length || m->bytes > FX_EDID_LIMIT ||
        offset >= m->bytes || length > m->bytes - offset) return 0;
    memcpy(buffer, m->raw + offset, length);
    return 1;
}

/* KMDOD can offer a monitor timing, never invent one from dimensions.
 * For now require explicit 8-bit digital sRGB and progressive timing. */
static __inline const FX_MODE *fx_candidate_mode(const FX_TOPOLOGY *t,
    const FX_MONITOR *monitor, FX_EDID *scratch)
{
    unsigned i;
    if (!monitor || monitor->link != FxConnected ||
        !fx_parse_edid(scratch, monitor->raw, monitor->bytes) ||
        !scratch->srgb || scratch->digitalBits != 8) return NULL;
    for (i = 0; i < scratch->count; ++i) {
        const FX_MODE *m = &scratch->modes[i];
        if (m->origin == FxDetailed && !m->interlaced && !(m->flags & 0x60u) &&
            m->width == t->sourceWidth && m->height == t->sourceHeight) return m;
    }
    return NULL;
}

/* Strict subset of DCB 4.0. Read tables only within the first checksummed
 * legacy PCI image. Offsets are relative to that image. */
static __inline int fx_table(const unsigned char *rom, unsigned bytes, unsigned pos,
    unsigned header, unsigned stride, unsigned *end)
{
    const unsigned char *p;
    if (pos < 0x38 || pos > bytes || bytes - pos < header) return 0;
    p = rom + pos;
    if (p[0] != 0x40 || p[1] < header || !p[2] || p[3] != stride) return 0;
    *end = pos + p[1] + (unsigned)p[2] * stride;
    return *end <= bytes;
}

static __inline FX_CONNECTOR fx_connector(unsigned code)
{
    switch (code) {
    case 0x00: return FxVga;
    case 0x01: case 0x30: case 0x31: return FxDvi;
    case 0x61: case 0x63: return FxHdmi;
    case 0x46: case 0x48: return FxDp;
    default: return FxOther;
    }
}

/* DCB 4.0 connector A-G bits and GPIO function tags. See NVIDIA DCB
 * 4.x and Nouveau nvkm/{engine/disp/conn,subdev/bios/gpio}.c. */
static __inline void fx_hpd_route(FX_TARGET *t, const unsigned char *jack,
    const unsigned char *rom, unsigned bytes, unsigned gpio)
{
    static const unsigned char tags[] = {7,8,0x51,0x52,0x5e,0x5f,0x60};
    unsigned i, bit, end;
    t->hpdMask = ((jack[1] >> 4) & 3u) | ((jack[2] & 3u) << 2) | ((jack[3] & 7u) << 4);
    if (!t->hpdMask || (t->hpdMask & (t->hpdMask - 1u)) ||
        !fx_table(rom, bytes, gpio, 4, 4, &end)) return;
    for (bit = 0; bit < 7 && !(t->hpdMask & (1u << bit)); ++bit) {}
    if (bit == 7) return;
    for (i = gpio + rom[gpio+1]; i < end; i += 4) {
        unsigned logic;
        if (rom[i+1] != tags[bit]) continue;
        if (t->hpdValid) { t->hpdValid = 0; return; }
        logic = rom[i+3];
        if (((logic >> 3) & 1u) == ((logic >> 5) & 1u)) return;
        t->gpio = rom[i] & 31u;
        t->activeHigh = (logic >> 5) & 1u;
        t->hpdValid = 1;
    }
}

/* Validate ROM identity independent of whether the DCB decoder understands
 * its output tables. No ROM instructions are ever executed. */
static __inline int fx_rom_identity(const unsigned char *rom,unsigned bytes,unsigned device,unsigned *pcirOffset,unsigned *pcirLimit)
{
    unsigned pcir,pcirEnd;
    if (!rom || bytes < 512 || rom[0] != 0x55 || rom[1] != 0xaa ||
        bytes != 512u * rom[2] || !fx_checksum(rom, bytes)) return 0;
    pcir = fx_le16(rom + 0x18);
    if (pcir < 0x38 || pcir > bytes - 24 || rom[pcir] != 'P' || rom[pcir+1] != 'C' ||
        rom[pcir+2] != 'I' || rom[pcir+3] != 'R' || rom[pcir+20] != 0 ||
        fx_le16(rom + pcir + 16) != rom[2] ||
        !ferrox_pci_match(fx_le16(rom + pcir + 4), device, rom[pcir+15]) ||
        fx_le16(rom + pcir + 6) != device) return 0;
    pcirEnd = pcir + fx_le16(rom + pcir + 10);
    if (pcirEnd < pcir + 24 || pcirEnd > bytes) return 0;
    if(pcirOffset)*pcirOffset=pcir;
    if(pcirLimit)*pcirLimit=pcirEnd;
    return 1;
}
/* CRC32 is a comparison fingerprint, not a signature or trust decision. */
static __inline unsigned fx_rom_crc32(const unsigned char *rom,unsigned bytes)
{
    unsigned i,j,crc=~0u;
    for(i=0;i<bytes;++i) {
        crc^=rom[i];
        for(j=0;j<8;++j)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return ~crc;
}
static __inline int fx_decode_board(FX_TOPOLOGY *t, const unsigned char *rom,
    unsigned bytes, unsigned device)
{
    unsigned pcir, dcb, ccb, conn, de, ce, te, i, pcirEnd;
    if(!fx_rom_identity(rom,bytes,device,&pcir,&pcirEnd))return 0;
    dcb = fx_le16(rom + 0x36);
    if (!fx_table(rom, bytes, dcb, 27, 8, &de) ||
        fx_le16(rom + dcb + 6) != 0xbdcb || fx_le16(rom + dcb + 8) != 0x4edc)
        return 0;
    ccb = fx_le16(rom + dcb + 4);
    conn = fx_le16(rom + dcb + 20);
    if (!fx_table(rom, bytes, ccb, 5, 4, &ce) || !fx_table(rom, bytes, conn, 5, 4, &te) ||
        (dcb < ce && ccb < de) || (dcb < te && conn < de) || (ccb < te && conn < ce) ||
        (dcb < pcirEnd && pcir < de) || (ccb < pcirEnd && pcir < ce) ||
        (conn < pcirEnd && pcir < te)) return 0;
    for (i = 0; i < rom[dcb+2]; ++i) {
        const unsigned char *entry = rom + dcb + rom[dcb+1] + 8u*i;
        unsigned type = entry[0] & 15u, port = entry[0] >> 4;
        unsigned id = entry[1] >> 4, heads = entry[1] & 15u;
        FX_TARGET *target;
        if (type == 14) break;
        if (type == 15) continue;
        if ((type != 0 && type != 2 && type != 6) || !heads || heads > 3 ||
            id >= rom[conn+2] || port == 15 || port >= rom[ccb+2]) return 0;
        target = fx_target(t, id);
        if (!target) {
            unsigned tech = rom[conn + rom[conn+1] + id*4];
            if (t->count == FX_OUTPUT_LIMIT) return 0;
            target = &t->targets[t->count++];
            target->id = id;
            target->connector = fx_connector(tech);
            target->port = port;
            {
                const unsigned char *pad = rom + ccb + rom[ccb+1] + port*4;
                target->access = pad[3];
                target->bus = pad[0] & 15u;
                target->speed = pad[0] >> 4;
                target->hybrid = pad[1] & 1u;
                fx_hpd_route(target, rom + conn + rom[conn+1] + id*4,
                             rom, bytes, fx_le16(rom + dcb + 10));
            }
            if (target->connector == FxOther ||
                (target->access != 5 && target->access != 6)) return 0;
        }
        /* Multiple encoder routes can share a single jack, e.g. DVI-I. */
        if (target->port != port || (target->routes & (1u << type))) return 0;
        if ((type == 0 && target->connector != FxVga && target->connector != FxDvi) ||
            (type == 6 && target->connector != FxDp) ||
            (type == 2 && target->connector == FxVga)) return 0;
        target->routes |= 1u << type;
        target->headMask |= heads;
    }
    return t->count != 0;
}

static __inline int fx_discover(FX_TOPOLOGY *t, const unsigned char *rom,
    unsigned bytes, unsigned device)
{
    memset(t, 0, sizeof(*t));
    if (fx_decode_board(t, rom, bytes, device)) return 1;
    memset(t, 0, sizeof(*t));
    return 0;
}
