#pragma once
#include "framebuffer.h"
#include "topology.h"

/* Fixed-mode policy for a future single-head POST-backed VidPN.
 * Firmware target IDs are not necessarily DCB connector IDs. The caller
 * must establish the physical association independently; dimensions alone
 * cannot establish a scanout route or timing. No hardware access here. */
typedef struct {
    unsigned source, target, width, height, pitch;
    FX_PIXEL format;
    unsigned identityScaling, identityRotation, defaultGamma, noProtection;
} FX_PATH_REQUEST;

typedef struct {
    unsigned target;
    FX_LAYOUT layout;
    unsigned pixelHz, totalX, totalY;
    int ready;
    int firmware; /* Timing is whatever firmware set, reported as unspecified. */
} FX_FIXED_PATH;

static __inline int fx_fixed_path(FX_FIXED_PATH *out, const FX_FRAME *frame,
    FX_TOPOLOGY *topology, unsigned target, int routeVerified, FX_EDID *scratch)
{
    FX_FIXED_PATH empty = {0};
    const FX_MODE *mode;
    FX_TARGET *connector;
    if (!out) return 0;
    *out = empty;
    if (!routeVerified || !frame || !frame->owned || !frame->pixels ||
        !topology || topology->count > FX_OUTPUT_LIMIT || !scratch ||
        !fx_surface_bytes(frame->post.layout) ||
        frame->bytes != fx_surface_bytes(frame->post.layout)) return 0;
    connector = fx_target(topology, target);
    if (!connector || !connector->headMask ||
        topology->sourceWidth != frame->post.layout.width ||
        topology->sourceHeight != frame->post.layout.height) return 0;
    mode = fx_candidate_mode(topology, fx_monitor(topology, target), scratch);
    if (!mode || !mode->pixelHz || mode->totalX < mode->width ||
        mode->totalY < mode->height) return 0;
    out->target = target;
    out->layout = frame->post.layout;
    out->pixelHz = mode->pixelHz;
    out->totalX = mode->totalX;
    out->totalY = mode->totalY;
    out->ready = 1;
    return 1;
}

/* Validate timing for native mode-set construction. Use exact rational
 * frequencies, not rounded integer Hz. Bound the denominator to UINT32. */
static __inline int fx_fixed_timing_valid(const FX_FIXED_PATH *fixed)
{
    if (!fixed || !fixed->ready || !fx_surface_bytes(fixed->layout)) return 0;
    if (fixed->firmware) return !fixed->pixelHz && !fixed->totalX && !fixed->totalY;
    return fixed->pixelHz && fixed->totalX >= fixed->layout.width &&
        fixed->totalY >= fixed->layout.height && fixed->totalX &&
        fixed->totalY <= 0xffffffffu / fixed->totalX;
}

/* Reject cloning, transforms, unverified routes and arbitrary mode changes.
 * This checks a proposed fixed-mode path, not hardware timing programming. */
static __inline int fx_path_supported(const FX_FIXED_PATH *fixed,
    const FX_PATH_REQUEST *paths, unsigned count)
{
    const FX_PATH_REQUEST *p;
    if (!count) return 1;
    if (!fixed || !fixed->ready || !paths || count != 1) return 0;
    p = paths;
    return p->source == 0 && p->target == fixed->target &&
        p->width == fixed->layout.width && p->height == fixed->layout.height &&
        p->pitch == fixed->layout.pitch && p->format == fixed->layout.format &&
        p->identityScaling == 1 && p->identityRotation == 1 &&
        p->defaultGamma == 1 && p->noProtection == 1;
}
