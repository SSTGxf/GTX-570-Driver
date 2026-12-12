#pragma once
#include "display_session.h"

/* Software-only scanout session. Storage is owned by the caller and must be
 * ordinary resident CPU memory, never a hardware aperture. All source and
 * metadata buffers are stable, readable, and disjoint from the destination.
 * Full initialization is mandatory before accepting incremental updates. */
typedef struct {
    FX_DISPLAY_SESSION session;
    FX_FRAME shadow;
    int initialized;
} FX_SHADOW_DISPLAY;
static __inline int fx_shadow_open(FX_SHADOW_DISPLAY *s,const FX_FIXED_PATH *fixed,
    unsigned char *pixels,unsigned bytes)
{
    FX_SHADOW_DISPLAY empty={0};
    unsigned required;
    if(!s || s->shadow.pixels || !fixed || !fixed->ready || !pixels ||
       !(required=fx_surface_bytes(fixed->layout)) || bytes<required) return 0;
    *s=empty;s->session.path=*fixed;
    s->shadow.post.layout=fixed->layout;s->shadow.pixels=pixels;
    s->shadow.bytes=required;s->shadow.owned=s->shadow.writable=1;
    return 1;
}
static __inline int fx_shadow_commit(FX_SHADOW_DISPLAY *s,const FX_PATH_REQUEST *p,unsigned n)
{
    if(!s || !s->shadow.pixels || !fx_session_commit(&s->session,p,n)) return 0;
    s->shadow.committed=s->session.committed;
    s->shadow.visible=0;s->initialized=0;return 1;
}
static __inline int fx_shadow_visible(FX_SHADOW_DISPLAY *s,int visible)
{
    if(!s || !s->shadow.pixels || !fx_session_visibility(&s->session,0,visible)) return 0;
    s->shadow.visible=visible;
    if(!visible) s->initialized=0;
    return 1;
}
static __inline int fx_shadow_present(FX_SHADOW_DISPLAY *s,const unsigned char *src,
    unsigned bytes,FX_LAYOUT layout,const FX_MOVE *moves,unsigned n,
    const FX_RECT *dirty,unsigned d)
{
    FX_RECT full;
    if(!s || s->session.quarantined || !s->session.committed || !s->session.visible)
        return 0;
    if(!s->initialized) {
        /* Validate the entire caller batch even though initialization copies
           the complete current source and does not need screen-to-screen moves. */
        unsigned i;
        if(n>FX_PRESENT_RECT_LIMIT || d>FX_PRESENT_RECT_LIMIT ||
            (n && !moves) || (d && !dirty)) return 0;
        for(i=0;i<n;++i) if(!fx_move_valid(moves[i],s->shadow.post.layout)) return 0;
        for(i=0;i<d;++i) if(!fx_rect_valid(dirty[i],s->shadow.post.layout)) return 0;
        full.left=full.top=0;full.right=(int)s->shadow.post.layout.width;
        full.bottom=(int)s->shadow.post.layout.height;
        if(!fx_frame_copy(&s->shadow,src,bytes,layout,full)) return 0;
        s->initialized=1;return 1;
    }
    return fx_present_batch(&s->shadow,src,bytes,layout,moves,n,dirty,d);
}
static __inline void fx_shadow_quarantine(FX_SHADOW_DISPLAY *s)
{
    if(!s) return;
    fx_session_invalidate(&s->session,1);
    s->shadow.committed=s->shadow.visible=s->shadow.writable=0;
    s->initialized=0;
}
/* Caller releases its CPU memory separately. No GPU ownership implied. */
static __inline void fx_shadow_close(FX_SHADOW_DISPLAY *s)
{
    FX_SHADOW_DISPLAY empty={0};
    if(s) *s=empty;
}
