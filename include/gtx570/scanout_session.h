#pragma once
#include "shadow_display.h"
/* Metadata owner for a qualified mapping plus CPU shadow. All operations
 * serialized externally. It does not acquire hardware or establish gates. */
typedef struct { FX_FRAME frame; FX_SHADOW_DISPLAY shadow; } FX_SCANOUT_SESSION;
static __inline int fx_scanout_layout_matches(const FX_FIXED_PATH *fixed,const FX_POST *post)
{
    return fixed && post && fx_fixed_timing_valid(fixed) &&
        fixed->layout.width==post->layout.width &&
        fixed->layout.height==post->layout.height &&
        fixed->layout.pitch==post->layout.pitch &&
        fixed->layout.format==post->layout.format;
}
static __inline int fx_scanout_open(FX_SCANOUT_SESSION *s,const FX_FIXED_PATH *fixed,
    unsigned char *cpu,unsigned bytes)
{
    if(!s || !s->frame.owned || !s->frame.writable || !s->frame.pixels ||
       s->frame.committed || s->frame.visible || s->frame.bytes!=fx_surface_bytes(s->frame.post.layout) ||
       !fx_scanout_layout_matches(fixed,&s->frame.post) || cpu==s->frame.pixels)return 0;
    return fx_shadow_open(&s->shadow,fixed,cpu,bytes);
}
static __inline int fx_scanout_commit(FX_SCANOUT_SESSION *s,const FX_PATH_REQUEST *p,unsigned count)
{
    if(!s || !s->frame.owned || !s->frame.writable ||
       !fx_shadow_commit(&s->shadow,p,count))return 0;
    s->frame.committed=s->shadow.session.committed;s->frame.visible=0;
    return 1;
}
static __inline int fx_scanout_visible(FX_SCANOUT_SESSION *s,unsigned source,int visible)
{
    if(!s || source || !s->frame.owned || !s->frame.writable ||
       !fx_shadow_visible(&s->shadow,visible))return 0;
    s->frame.visible=s->shadow.session.visible;return 1;
}
static __inline void fx_scanout_quarantine(FX_SCANOUT_SESSION *s)
{
    if(!s)return;
    fx_shadow_quarantine(&s->shadow);
    s->frame.committed=s->frame.visible=s->frame.writable=0;
}
static __inline void fx_scanout_close(FX_SCANOUT_SESSION *s)
{
    if(!s)return;
    fx_scanout_quarantine(s);fx_shadow_close(&s->shadow);fx_frame_detach(&s->frame);
}
