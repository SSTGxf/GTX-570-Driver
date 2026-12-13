#pragma once
#include "topology.h"

/* E-DDC combined transfer, 7-bit addresses. Backend must serialize the bus,
 * use repeated STARTs, final NACK/STOP and enforce the transaction timeout.
 * Return exact read count or a negative error. No active DDC write backend enabled. */
typedef struct {
    unsigned address, length;
    unsigned char *data;
    int read;
} FX_I2C_MSG;
typedef struct {
    void *context;
    int (*sample)(void *, unsigned gpio); /* raw 0/1 or negative error */
    int (*transfer)(void *, unsigned bus, FX_I2C_MSG *, unsigned count,
                    unsigned kHz, unsigned timeoutMs);
} FX_DDC;

static __inline FX_LINK fx_hpd(const FX_TARGET *t, const FX_DDC *io)
{
    int raw;
    if (!t->hpdValid || !io || !io->sample) return FxUnobserved;
    raw = io->sample(io->context, t->gpio);
    if (raw != 0 && raw != 1) return FxUnobserved;
    return (unsigned)raw == t->activeHigh ? FxConnected : FxDisconnected;
}

/* See Linux drm_edid.c drm_do_probe_ddc_edid. Omit the segment pointer
 * for blocks 0/1 for compatibility with plain DDC monitors. */
static __inline int fx_ddc_block(const FX_TARGET *t, const FX_DDC *io,
    unsigned block, unsigned char *out)
{
    unsigned char segment = (unsigned char)(block / 2u);
    unsigned char offset = (unsigned char)((block & 1u) * 128u);
    FX_I2C_MSG msgs[] = {{0x30,1,&segment,0},{0x50,1,&offset,0},{0x50,128,out,1}};
    if (!io || !io->transfer || !out || block >= FX_EDID_LIMIT / 128u ||
        t->access != 5 || t->hybrid || t->bus > 3 || t->speed > 7 ||
        t->connector == FxDp) return 0;
    return io->transfer(io->context, t->bus, segment ? msgs : msgs + 1,
        segment ? 3u : 2u, t->speed == 7 ? 60u : 100u, 50u) == 128 &&
        fx_checksum(out, 128);
}

/* Caller owns adapter lock and powered bus. Require matching samples on
 * both sides of the read. Never publish a partial or stale descriptor. */
static __inline FX_LINK fx_poll_monitor(FX_TOPOLOGY *top, unsigned id,
    const FX_DDC *io, FX_EDID *scratch)
{
    FX_TARGET *t = fx_target(top, id);
    FX_MONITOR *m = fx_monitor(top, id);
    unsigned char data[FX_EDID_LIMIT] = {0};
    unsigned n = 0, blocks = 1;
    FX_LINK before, after;
    if (!t || !m) return FxUnobserved;
    before = fx_hpd(t, io);
    if (before == FxConnected || !t->hpdMask) {
        while (n < blocks && fx_ddc_block(t, io, n, data + 128u*n)) {
            if (!n) blocks = 1u + data[126];
            ++n;
            if (blocks > FX_EDID_LIMIT / 128u) break;
        }
    }
    after = fx_hpd(t, io);
    if (before != after) after = FxUnobserved;
    if (n == blocks && (after == FxConnected || !t->hpdMask) &&
        fx_observe(m, FxConnected, data, n*128u, scratch)) return FxConnected;
    fx_observe(m, after, NULL, 0, scratch);
    return m->link;
}
