#pragma once
#include "framebuffer.h"
#define FX_PRESENT_RECT_LIMIT 4096u
typedef struct { int x, y; FX_RECT dst; } FX_MOVE;

/* Present into a resident CPU shadow buffer, not MMIO. All rectangles
 * must be in bounds before any mutation. OS pointers must be captured
 * and source pages pinned by the future DDI bridge. */
static __inline int fx_rect_valid(FX_RECT r, FX_LAYOUT l)
{
    return r.left >= 0 && r.top >= 0 && r.right > r.left &&
        r.bottom > r.top && (unsigned)r.right <= l.width &&
        (unsigned)r.bottom <= l.height;
}

static __inline int fx_move_valid(FX_MOVE m, FX_LAYOUT l)
{
    unsigned w,h;
    if (!fx_rect_valid(m.dst,l) || m.x < 0 || m.y < 0) return 0;
    w=(unsigned)(m.dst.right-m.dst.left);
    h=(unsigned)(m.dst.bottom-m.dst.top);
    return (unsigned)m.x <= l.width-w && (unsigned)m.y <= l.height-h;
}

/* memmove semantics for overlapping rectangles; reverse row order for
 * downward movement, reverse byte order for same-row rightward moves. */
static __inline void fx_move_shadow(unsigned char *pixels, FX_LAYOUT l, FX_MOVE m)
{
    unsigned row, h=(unsigned)(m.dst.bottom-m.dst.top);
    unsigned n=4u*(unsigned)(m.dst.right-m.dst.left);
    for (row=0; row<h; ++row) {
        unsigned k=m.dst.top>m.y ? h-1-row : row;
        unsigned char *d=pixels+((unsigned)m.dst.top+k)*l.pitch+4u*(unsigned)m.dst.left;
        unsigned char *s=pixels+((unsigned)m.y+k)*l.pitch+4u*(unsigned)m.x;
        unsigned i;
        if (d>s && d<s+n) { for(i=n;i>0;--i) d[i-1]=s[i-1]; }
        else { for(i=0;i<n;++i) d[i]=s[i]; }
    }
}

static __inline int fx_present_batch(FX_FRAME *shadow, const unsigned char *src,
    unsigned sourceBytes, FX_LAYOUT source, const FX_MOVE *moves, unsigned moveCount,
    const FX_RECT *dirty, unsigned dirtyCount)
{
    FX_LAYOUT l;
    unsigned i, required=fx_surface_bytes(source);
    if (!shadow || !shadow->owned || !shadow->writable || !shadow->committed ||
        !shadow->visible || !shadow->pixels || !src || !required ||
        required>sourceBytes || moveCount>FX_PRESENT_RECT_LIMIT ||
        dirtyCount>FX_PRESENT_RECT_LIMIT || (moveCount && !moves) ||
        (dirtyCount && !dirty)) return 0;
    l=shadow->post.layout;
    if (!fx_surface_bytes(l) || shadow->bytes!=fx_surface_bytes(l) ||
        l.width!=source.width || l.height!=source.height || l.format!=source.format)
        return 0;
    /* Caller guarantees source, lists and destination are disjoint except
       for the intentional screen-to-screen moves. */
    for(i=0;i<moveCount;++i) if(!fx_move_valid(moves[i],l)) return 0;
    for(i=0;i<dirtyCount;++i) if(!fx_rect_valid(dirty[i],l)) return 0;
    for(i=0;i<moveCount;++i) fx_move_shadow(shadow->pixels,l,moves[i]);
    for(i=0;i<dirtyCount;++i)
        if(!fx_frame_copy(shadow,src,sourceBytes,source,dirty[i])) return 0;
    return 1;
}
