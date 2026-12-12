#pragma once
#include "vidpn.h"
#include "present.h"
/* Host-only display session policy. A fixed path is supplied after verified
 * scanout evidence. A disconnect or reset invalidates both commit and
 * visibility. This never acquires or changes real display ownership. */
typedef struct {
    FX_FIXED_PATH path;
    int committed,visible,quarantined;
} FX_DISPLAY_SESSION;
static __inline int fx_session_commit(FX_DISPLAY_SESSION *s,
    const FX_PATH_REQUEST *p,unsigned count)
{
    if(!s || s->quarantined || !fx_path_supported(&s->path,p,count)) return 0;
    s->committed=count==1;s->visible=0;return 1;
}
static __inline int fx_session_visibility(FX_DISPLAY_SESSION *s,unsigned source,int visible)
{
    if(!s || s->quarantined || source || (visible!=0 && visible!=1) ||
        (visible && (!s->path.ready || !s->committed))) return 0;
    s->visible=visible;return 1;
}
static __inline void fx_session_invalidate(FX_DISPLAY_SESSION *s,int quarantine)
{
    if(!s) return;
    s->path.ready=0;s->committed=0;s->visible=0;
    if(quarantine) s->quarantined=1;
}
/* Capture rectangle lists into caller-owned resident memory before
 * presentation. Validate all entries before copying any. No OS pointers
 * may be passed unless their lifetime and readability are established. */
static __inline int fx_capture_rects(FX_LAYOUT layout,const FX_MOVE *moves,unsigned n,
    const FX_RECT *dirty,unsigned d,FX_MOVE *outMoves,unsigned moveCapacity,
    FX_RECT *outDirty,unsigned dirtyCapacity)
{
    unsigned i;
    if(!fx_surface_bytes(layout) || n>FX_PRESENT_RECT_LIMIT || d>FX_PRESENT_RECT_LIMIT ||
       n>moveCapacity || d>dirtyCapacity || (n && (!moves || !outMoves)) ||
       (d && (!dirty || !outDirty))) return 0;
    for(i=0;i<n;++i) if(!fx_move_valid(moves[i],layout)) return 0;
    for(i=0;i<d;++i) if(!fx_rect_valid(dirty[i],layout)) return 0;
    for(i=0;i<n;++i) outMoves[i]=moves[i];
    for(i=0;i<d;++i) outDirty[i]=dirty[i];
    return 1;
}
