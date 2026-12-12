#pragma once
#include <string.h>

/* Bounded E-EDID 1.x parser. Caller supplies storage (not a kernel stack
 * temporary). Mode entries are monitor evidence, never GPU capabilities. */
#define FX_EDID_LIMIT 512u
#define FX_MODE_LIMIT 96u
typedef enum { FxEstablished, FxStandard, FxDetailed, FxCtaVideo } FX_ORIGIN;
typedef struct {
    unsigned width, height, milliHz; /* frame rate, not field rate */
    unsigned pixelHz, totalX, totalY;
    unsigned hOffset, hSync, vOffset, vSync;
    unsigned interlaced, flags;
    FX_ORIGIN origin;
} FX_MODE;

typedef struct {
    char manufacturer[4];
    unsigned product, widthMm, heightMm, revision, extensions;
    unsigned digitalBits, srgb, skipped, count;
    FX_MODE modes[FX_MODE_LIMIT];
} FX_EDID;

static __inline unsigned fx_le16(const unsigned char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static __inline int fx_checksum(const unsigned char *p, unsigned size)
{
    unsigned i, sum = 0;
    for (i = 0; i < size; ++i) sum += p[i];
    return !(sum & 255u);
}

static __inline int fx_nominal(FX_EDID *e, FX_ORIGIN origin, unsigned w, unsigned h,
    unsigned hz, unsigned interlaced)
{
    FX_MODE *m;
    unsigned i;
    for (i = 0; i < e->count; ++i) {
        m = &e->modes[i];
        if (m->origin == origin && m->width == w && m->height == h &&
            m->milliHz == hz * 1000u && m->interlaced == interlaced) return 1;
    }
    if (e->count == FX_MODE_LIMIT) return 0;
    m = &e->modes[e->count++];
    m->origin = origin;
    m->width = w;
    m->height = h;
    m->milliHz = hz * 1000u;
    m->interlaced = interlaced;
    return 1;
}

static __inline int fx_standard(FX_EDID *e, const unsigned char *p)
{
    unsigned h, w;
    if (p[0] == 1 && p[1] == 1) return 1;
    if (!p[0] || p[0] == 1) return 0;
    w = ((unsigned)p[0] + 31u) * 8u;
    switch (p[1] >> 6) {
    case 0: h = e->revision < 3 ? w : w * 10u / 16u; break;
    case 1: h = w * 3u / 4u; break;
    case 2: h = w * 4u / 5u; break;
    default: h = w * 9u / 16u; break;
    }
    return fx_nominal(e, FxStandard, w, h, 60u + (p[1] & 63u), 0);
}

static __inline int fx_detailed(FX_EDID *e, const unsigned char *d)
{
    unsigned hBlank, vBlank, pixels;
    unsigned long long rate;
    FX_MODE *m;
    if (e->count == FX_MODE_LIMIT || !fx_le16(d)) return 0;
    m = &e->modes[e->count];
    m->origin = FxDetailed;
    m->pixelHz = fx_le16(d) * 10000u;
    m->width = d[2] | ((d[4] & 240u) << 4);
    m->height = d[5] | ((d[7] & 240u) << 4);
    hBlank = d[3] | ((d[4] & 15u) << 8);
    vBlank = d[6] | ((d[7] & 15u) << 8);
    m->hOffset = d[8] | ((d[11] & 192u) << 2);
    m->hSync = d[9] | ((d[11] & 48u) << 4);
    m->vOffset = (d[10] >> 4) | ((d[11] & 12u) << 2);
    m->vSync = (d[10] & 15u) | ((d[11] & 3u) << 4);
    if (!m->width || !m->height || !m->hSync || !m->vSync ||
        m->hOffset + m->hSync > hBlank || m->vOffset + m->vSync > vBlank) return 0;
    m->totalX = m->width + hBlank;
    m->totalY = m->height + vBlank;
    m->flags = d[17];
    m->interlaced = d[17] >> 7;
    if (m->interlaced) {
        m->height *= 2;
        m->totalY = 2 * m->totalY + 1;
    }
    pixels = m->totalX * m->totalY;
    rate = ((unsigned long long)m->pixelHz * 1000u + pixels / 2u) / pixels;
    if (!rate || rate > 0xffffffffu) return 0;
    m->milliHz = (unsigned)rate;
    ++e->count;
    return 1;
}

static __inline int fx_descriptor(FX_EDID *e, const unsigned char *d)
{
    unsigned i;
    if (fx_le16(d)) return fx_detailed(e, d);
    if (d[2] || (d[4] && (d[3] != 0xfd || e->revision < 4))) return 0;
    switch (d[3]) {
    case 0xfa: /* six additional standard timings */
        for (i = 5; i < 17; i += 2) if (!fx_standard(e, d + i)) return 0;
        break;
    case 0xfd: /* range limits, including EDID 1.4 offset bits */
        if (d[4] & 0xf0u || !d[5] || !d[7] ||
            d[5] + ((d[4] & 1u) ? 255u : 0u) > d[6] + ((d[4] & 2u) ? 255u : 0u) ||
            d[7] + ((d[4] & 4u) ? 255u : 0u) > d[8] + ((d[4] & 8u) ? 255u : 0u))
            return 0;
        break;
    case 0xfc: case 0xfe: case 0xff:
        for (i = 5; i < 18 && d[i] != 10; ++i)
            if (d[i] < 32 || d[i] > 126) return 0;
        break;
    case 0x10: /* unused descriptor */
        for (i = 5; i < 18; ++i) if (d[i]) return 0;
        break;
    default:
        if (d[3] > 0x0f && d[3] < 0xf7) return 0;
        ++e->skipped;
    }
    return 1;
}

/* Common CTA VICs only. Unrecognized codes never create guessed modes. */
static __inline int fx_video_code(FX_EDID *e, unsigned code)
{
    if (code >= 129 && code <= 192) code -= 128;
    switch (code) {
    case 1: return fx_nominal(e, FxCtaVideo, 640, 480, 60, 0);
    case 2: case 3: return fx_nominal(e, FxCtaVideo, 720, 480, 60, 0);
    case 4: case 19: return fx_nominal(e, FxCtaVideo, 1280, 720, code == 4 ? 60 : 50, 0);
    case 5: case 20: return fx_nominal(e, FxCtaVideo, 1920, 1080, code == 5 ? 30 : 25, 1);
    case 16: case 31: return fx_nominal(e, FxCtaVideo, 1920, 1080, code == 16 ? 60 : 50, 0);
    case 32: case 33: case 34:
        return fx_nominal(e, FxCtaVideo, 1920, 1080, code == 32 ? 24 : code == 33 ? 25 : 30, 0);
    default: ++e->skipped; return 1;
    }
}

static __inline int fx_cta(FX_EDID *e, const unsigned char *b)
{
    unsigned end = b[2], i = 4, detailed = 0;
    if (!b[1] || end > 127 || (end && end < 4)) return 0;
    if (!end) end = 4;
    if (b[1] < 3) i = end;
    while (i < end) {
        unsigned tag = b[i] >> 5, len = b[i] & 31u, j;
        ++i;
        if (len > end - i || (tag == 7 && !len)) return 0;
        if (tag == 2) {
            for (j = 0; j < len; ++j) if (!fx_video_code(e, b[i+j])) return 0;
        } else ++e->skipped;
        i += len;
    }
    while (i + 18 <= 127 && fx_le16(b + i)) {
        if (!b[2] || !fx_detailed(e, b + i)) return 0;
        i += 18;
        ++detailed;
    }
    while (i < 127) if (b[i++]) return 0;
    return b[1] == 1 || (b[3] & 15u) <= detailed;
}

static __inline int fx_parse_blocks(FX_EDID *e, const unsigned char *b, unsigned bytes)
{
    static const unsigned char header[8] = {0,255,255,255,255,255,255,0};
    /* Bits 0..7 of byte 35, then byte 36, then byte 37 bit 7. */
    static const unsigned short established[17][3] = {
        {800,600,60},{800,600,56},{640,480,75},{640,480,72},
        {640,480,67},{640,480,60},{720,400,88},{720,400,70},
        {1280,1024,75},{1024,768,75},{1024,768,70},{1024,768,60},
        {1024,768,43},{832,624,75},{800,600,75},{800,600,72},{1152,870,75}
    };
    unsigned id, i;
    if (!b || bytes < 128 || bytes > FX_EDID_LIMIT || bytes != 128u * (1u + b[126]) ||
        b[18] != 1 || b[19] > 4 || (b[8] & 128u)) return 0;
    for (i = 0; i < 8; ++i) if (b[i] != header[i]) return 0;
    for (i = 0; i < bytes; i += 128) if (!fx_checksum(b + i, 128)) return 0;
    id = ((unsigned)b[8] << 8) | b[9];
    for (i = 0; i < 3; ++i) {
        unsigned letter = (id >> (10 - 5 * i)) & 31u;
        if (!letter || letter > 26) return 0;
        e->manufacturer[i] = (char)('A' + letter - 1);
    }
    e->revision = b[19];
    e->product = fx_le16(b + 10);
    e->srgb = (b[24] & 4u) != 0;
    if (e->revision >= 4 && (b[20] & 128u)) {
        unsigned depth = (b[20] >> 4) & 7u;
        if (depth == 7) return 0;
        if (depth) e->digitalBits = 4u + depth * 2u;
    }
    if (b[21] && b[22]) {
        e->widthMm = 10u * b[21];
        e->heightMm = 10u * b[22];
    }
    for (i = 0; i < 17; ++i) {
        unsigned mask = i == 16 ? 128u : 1u << (i % 8);
        if ((b[35 + i / 8] & mask) && !fx_nominal(e, FxEstablished,
            established[i][0], established[i][1], established[i][2], i == 12)) return 0;
    }
    for (i = 38; i < 54; i += 2) if (!fx_standard(e, b + i)) return 0;
    for (i = 54; i < 126; i += 18) if (!fx_descriptor(e, b + i)) return 0;
    e->extensions = b[126];
    for (i = 128; i < bytes; i += 128) {
        if (!b[i]) return 0;
        if (b[i] == 2) {
            if (!fx_cta(e, b + i)) return 0;
        } else ++e->skipped;
    }
    return 1;
}

static __inline int fx_parse_edid(FX_EDID *e, const unsigned char *b, unsigned bytes)
{
    if (!e) return 0;
    memset(e, 0, sizeof(*e));
    if (fx_parse_blocks(e, b, bytes)) return 1;
    memset(e, 0, sizeof(*e));
    return 0;
}
