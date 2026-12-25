#pragma once
#include "vidpn.h"
#include "present.h"

/* Display-only session on the linear surface left by firmware. Pixels are
 * the only thing written: no GPU register, timing or connector programming.
 * Caller serializes everything except fx_firmware_crash_write. */
#define FX_FIRMWARE_TARGET 0u
typedef struct {
    FX_FRAME frame;
    int active;   /* A VidPN path is committed. */
    int visible;
    int powered;
    int full;     /* The next present must replace every visible pixel. */
} FX_FIRMWARE_DISPLAY;

/* Windows display-only sources are always A8R8G8B8. X8R8G8B8 firmware
 * surfaces share its byte layout and ignore the alpha byte. */
static __inline int fx_firmware_path(FX_FIXED_PATH *out,const FX_FRAME *frame)
{
    FX_FIXED_PATH path={0};
    if(!out)return 0;
    *out=path;
    if(!frame || !frame->owned || !frame->pixels || !frame->bytes ||
       frame->bytes!=fx_surface_bytes(frame->post.layout))return 0;
    path.target=FX_FIRMWARE_TARGET;
    path.layout=frame->post.layout;
    path.layout.format=FxBgra;
    path.firmware=path.ready=1;
    *out=path;
    return 1;
}

static __inline int fx_firmware_open(FX_FIRMWARE_DISPLAY *d)
{
    if(!d || !d->frame.owned || !d->frame.pixels ||
       ((unsigned long long)d->frame.pixels&3u) ||
       d->frame.bytes!=fx_surface_bytes(d->frame.post.layout) || !d->frame.bytes)return 0;
    d->frame.writable=1;
    d->active=0;d->visible=d->powered=d->full=1;
    return 1;
}
static __inline int fx_firmware_writable(const FX_FIRMWARE_DISPLAY *d)
{
    return d && d->powered && d->frame.owned && d->frame.writable && d->frame.pixels;
}

/* Clip to the surface. Returns zero when nothing remains. */
static __inline int fx_firmware_clip(FX_RECT *r,FX_LAYOUT l)
{
    if(r->left<0)r->left=0;
    if(r->top<0)r->top=0;
    if(r->right>(int)l.width)r->right=(int)l.width;
    if(r->bottom>(int)l.height)r->bottom=(int)l.height;
    return r->left<r->right && r->top<r->bottom;
}

/* Smallest readable source, without assuming padding after the last row. */
static __inline unsigned fx_firmware_source_bytes(FX_LAYOUT l,unsigned pitch)
{
    FX_LAYOUT s=l;
    s.pitch=pitch;
    if(!fx_surface_bytes(s))return 0;
    return pitch*(l.height-1u)+4u*l.width;
}

typedef void (*FX_ROW_COPY)(void *,const void *,unsigned);
static __inline void fx_firmware_copy(FX_FIRMWARE_DISPLAY *d,const unsigned char *src,
    unsigned pitch,FX_RECT r,FX_ROW_COPY copy)
{
    FX_LAYOUT l=d->frame.post.layout;
    unsigned y,x,bytes;
    if(!fx_firmware_clip(&r,l))return;
    x=4u*(unsigned)r.left;
    bytes=4u*(unsigned)(r.right-r.left);
    for(y=(unsigned)r.top;y<(unsigned)r.bottom;++y)
        copy(d->frame.pixels+y*l.pitch+x,src+y*pitch+x,bytes);
}

/* The OS source is the complete, current surface, so a move is a copy of
 * its destination rectangle and scanout is never read back. A hidden or
 * unpowered source drops the update; becoming visible forces a full copy.
 * Returns zero only for a malformed request. */
static __inline int fx_firmware_present(FX_FIRMWARE_DISPLAY *d,const unsigned char *src,
    unsigned bytes,unsigned pitch,const FX_MOVE *moves,unsigned n,
    const FX_RECT *dirty,unsigned count,FX_ROW_COPY copy)
{
    unsigned i,need;
    if(!d || !src || !copy || (n && !moves) || (count && !dirty))return 0;
    if(!fx_firmware_writable(d) || !d->active || !d->visible)return 1;
    need=fx_firmware_source_bytes(d->frame.post.layout,pitch);
    if(!need || bytes<need)return 0;
    if(d->full || n>FX_PRESENT_RECT_LIMIT || count>FX_PRESENT_RECT_LIMIT) {
        FX_RECT all;
        all.left=all.top=0;
        all.right=(int)d->frame.post.layout.width;
        all.bottom=(int)d->frame.post.layout.height;
        fx_firmware_copy(d,src,pitch,all,copy);
        d->full=0;
        return 1;
    }
    for(i=0;i<n;++i)fx_firmware_copy(d,src,pitch,moves[i].dst,copy);
    for(i=0;i<count;++i)fx_firmware_copy(d,src,pitch,dirty[i],copy);
    return 1;
}

static __inline void fx_firmware_black(FX_FIRMWARE_DISPLAY *d)
{
    FX_LAYOUT l;
    unsigned x,y;
    if(!fx_firmware_writable(d))return;
    l=d->frame.post.layout;
    for(y=0;y<l.height;++y) {
        volatile unsigned *row=(volatile unsigned *)(d->frame.pixels+y*l.pitch);
        for(x=0;x<l.width;++x)row[x]=0;
    }
    d->full=1;
}
static __inline void fx_firmware_commit(FX_FIRMWARE_DISPLAY *d,int active)
{
    if(!d)return;
    d->active=active!=0;
    fx_firmware_black(d);
    d->full=1;
}
static __inline void fx_firmware_visible(FX_FIRMWARE_DISPLAY *d,int visible)
{
    if(!d)return;
    d->visible=visible!=0;
    d->full=1;
    if(!visible)fx_firmware_black(d);
}
/* Resume stays dark until the OS makes the source visible again. */
static __inline void fx_firmware_power(FX_FIRMWARE_DISPLAY *d,int usable)
{
    if(!d)return;
    d->powered=usable!=0;
    d->visible=0;
    d->full=1;
}

/* Bugcheck path: any IRQL, no locks, no allocation, session flags ignored
 * apart from the mapping itself. Source is 32-bit, offscreen parts clipped. */
static __inline void fx_firmware_crash_write(const FX_FRAME *f,const unsigned char *src,
    unsigned w,unsigned h,unsigned stride,unsigned left,unsigned top)
{
    FX_LAYOUT l;
    unsigned x,y;
    if(!f || !f->owned || !f->writable || !f->pixels || !src)return;
    l=f->post.layout;
    if(left>=l.width || top>=l.height || w>0x3fffffffu || stride<4u*w)return;
    if(w>l.width-left)w=l.width-left;
    if(h>l.height-top)h=l.height-top;
    for(y=0;y<h;++y) {
        volatile unsigned *to=(volatile unsigned *)(f->pixels+(top+y)*l.pitch+4u*left);
        const unsigned char *from=src+(unsigned long long)y*stride;
        for(x=0;x<w;++x) {
            const unsigned char *p=from+4u*x;
            to[x]=(unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);
        }
    }
}
