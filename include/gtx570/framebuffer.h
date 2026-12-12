#pragma once
#include "gf110_probe.h"

/* Byte layout of the two accepted little-endian 32-bit POST formats. */
typedef enum { FxUnknownPixel, FxBgrx, FxBgra } FX_PIXEL;
typedef struct {
    unsigned width, height, pitch;
    FX_PIXEL format;
} FX_LAYOUT;

typedef struct {
    FX_LAYOUT layout;
    unsigned long long physical;
    unsigned target, acpi;
} FX_POST;

typedef void *(*FX_MAP)(unsigned long long, unsigned);
typedef void (*FX_UNMAP)(void *, unsigned);
typedef struct {
    FX_POST post;
    unsigned char *pixels;
    unsigned bytes;
    FX_UNMAP unmap;
    int owned, writable, committed, visible;
} FX_FRAME;

/* Policy limits, not GPU capabilities. Bound arithmetic even on 32-bit hosts. */
#define FX_FRAME_LIMIT (128u * 1024u * 1024u)
static __inline unsigned fx_surface_bytes(FX_LAYOUT s)
{
    if (!s.width || !s.height || s.width > 16384 || s.height > 16384 ||
        (s.format != FxBgrx && s.format != FxBgra) ||
        s.pitch < 4u * s.width || (s.pitch & 3u) ||
        s.pitch > FX_FRAME_LIMIT / s.height) return 0;
    return s.pitch * s.height;
}

/* Only a POST-provided physical interval wholly inside a single translated
 * framebuffer candidate. Include the padding the MMU maps on the last page. */
static __inline int fx_post_range(const FX_POST *post, const FERROX_RANGE *ranges,
    unsigned count, unsigned bytes)
{
    unsigned i, matches = 0;
    unsigned span = (bytes + 4095u) & ~4095u;
    if (!post || !ranges || count > FERROX_MAX_RANGES || !bytes ||
        bytes > FX_FRAME_LIMIT || !ferrox_range_valid(post->physical, span)) return 0;
    for (i = 0; i < count; ++i) {
        const FERROX_RANGE *r = &ranges[i];
        if (!ferrox_range_valid(r->start, r->length)) return 0;
        if (post->physical >= r->start + r->length ||
            r->start >= post->physical + span) continue;
        if (!r->framebuffer || r->registers || post->physical < r->start ||
            span > r->length || post->physical - r->start > r->length - span)
            return 0;
        ++matches;
    }
    return matches == 1;
}

/* Called only after a successful OS handoff. Never enable writes here. */
static __inline int fx_frame_attach(FX_FRAME *frame, const FX_POST *post,
    const FERROX_RANGE *ranges, unsigned count, FX_MAP map, FX_UNMAP unmap)
{
    unsigned bytes;
    unsigned char *pixels;
    if (!frame || frame->owned || frame->pixels || !post || !map || !unmap) return 0;
    bytes = fx_surface_bytes(post->layout);
    if (!fx_post_range(post, ranges, count, bytes)) return 0;
    pixels = (unsigned char *)map(post->physical, bytes);
    if (!pixels) return 0;
    frame->post = *post;
    frame->bytes = bytes;
    frame->unmap = unmap;
    frame->pixels = pixels;
    frame->owned = 1;
    frame->writable = frame->committed = frame->visible = 0;
    return 1;
}

static __inline void fx_frame_detach(FX_FRAME *frame)
{
    FX_FRAME empty = {0};
    unsigned char *pixels = frame->pixels;
    FX_UNMAP unmap = frame->unmap;
    unsigned bytes = frame->bytes;
    *frame = empty;
    if (pixels && unmap) unmap(pixels, bytes);
}

typedef struct { int left, top, right, bottom; } FX_RECT;

/* Same-coordinate dirty rectangle. Trusted, resident and disjoint CPU
 * buffers only. The caller must pin/validate any future OS source first. */
static __inline int fx_frame_copy(FX_FRAME *frame, const unsigned char *src,
    unsigned sourceBytes, FX_LAYOUT source, FX_RECT rect)
{
    FX_LAYOUT dst;
    unsigned y, rowBytes, required = fx_surface_bytes(source);
    if (!frame || !frame->owned || !frame->writable || !frame->committed ||
        !frame->visible || !frame->pixels || !src || !required || required > sourceBytes)
        return 0;
    dst = frame->post.layout;
    if (!frame->bytes || frame->bytes != fx_surface_bytes(dst) ||
        dst.format != source.format || dst.width != source.width || dst.height != source.height ||
        rect.left > rect.right || rect.top > rect.bottom) return 0;
    if (rect.left < 0) rect.left = 0;
    if (rect.top < 0) rect.top = 0;
    if (rect.right > (int)dst.width) rect.right = (int)dst.width;
    if (rect.bottom > (int)dst.height) rect.bottom = (int)dst.height;
    if (rect.left >= rect.right || rect.top >= rect.bottom) return 1;
    rowBytes = 4u * (unsigned)(rect.right - rect.left);
    for (y = (unsigned)rect.top; y < (unsigned)rect.bottom; ++y) {
        unsigned i, x = 4u * (unsigned)rect.left;
        unsigned char *d = frame->pixels + y * dst.pitch + x;
        const unsigned char *s = src + y * source.pitch + x;
        for (i = 0; i < rowBytes; ++i) d[i] = s[i];
    }
    return 1;
}
