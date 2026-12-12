#pragma once
#include "fences.h"
#define FX_VRAM_SLOTS 128u
#define FX_VRAM_PAGE 4096ull
/* Host-side residency ledger. Capacity must come from a verified memory
 * controller/backend, not PCI BAR aperture. No physical allocation or VM
 * programming occurs. Caller serializes all operations. */
typedef struct {
    unsigned long long id, offset, bytes, retireFence;
    int retiring;
} FX_VRAM_BLOCK;
typedef struct {
    unsigned long long capacity, reserved, used, nextId;
    FX_VRAM_BLOCK blocks[FX_VRAM_SLOTS];
    unsigned count;
    int ready;
} FX_VRAM;

static __inline int fx_vram_init(FX_VRAM *v, unsigned long long capacity,
    unsigned long long reserved, int measured)
{
    FX_VRAM empty = {0};
    if (!v || v->ready || !measured || !capacity || capacity%FX_VRAM_PAGE ||
        reserved%FX_VRAM_PAGE || reserved>=capacity) return 0;
    *v=empty; v->capacity=capacity; v->reserved=reserved; v->ready=1; return 1;
}
static __inline int fx_vram_align(unsigned long long value,
    unsigned long long align, unsigned long long *out)
{
    if (!out || align<FX_VRAM_PAGE || (align&(align-1)) ||
        value>~0ull-(align-1)) return 0;
    *out=(value+align-1)&~(align-1); return 1;
}
/* Sorted, nonoverlapping first-fit allocation. Never reuse retired memory
 * until a trusted completion fence says it is no longer in use. */
static __inline int fx_vram_alloc(FX_VRAM *v, unsigned long long bytes,
    unsigned long long align, FX_VRAM_BLOCK *out)
{
    unsigned i,j;
    unsigned long long pos,size,limit;
    FX_VRAM_BLOCK b={0};
    if (!v || !v->ready || !out || !bytes || v->count>=FX_VRAM_SLOTS ||
        v->nextId==~0ull || !fx_vram_align(bytes,FX_VRAM_PAGE,&size) ||
        v->reserved>v->capacity || v->used>v->capacity-v->reserved ||
        size>v->capacity-v->reserved-v->used ||
        !fx_vram_align(v->reserved,align,&pos)) return 0;
    for(i=0;i<=v->count;++i) {
        limit=i<v->count?v->blocks[i].offset:v->capacity;
        if(pos<=limit && size<=limit-pos) break;
        if(i==v->count || v->blocks[i].offset>v->capacity ||
           v->blocks[i].bytes>v->capacity-v->blocks[i].offset ||
           !fx_vram_align(v->blocks[i].offset+v->blocks[i].bytes,align,&pos)) return 0;
    }
    if(i>v->count) return 0;
    b.id=++v->nextId; b.offset=pos; b.bytes=size;
    for(j=v->count;j>i;--j) v->blocks[j]=v->blocks[j-1];
    v->blocks[i]=b; ++v->count; v->used+=size; *out=b; return 1;
}
static __inline int fx_vram_retire(FX_VRAM *v,unsigned long long id,
    const FX_FENCES *q,unsigned long long fence)
{
    unsigned i;
    if(!v || !v->ready || !id || !q || q->quarantined ||
       !fence || fence>q->issued || q->completed>q->issued) return 0;
    for(i=0;i<v->count;++i) if(v->blocks[i].id==id && !v->blocks[i].retiring) {
        v->blocks[i].retiring=1; v->blocks[i].retireFence=fence; return 1;
    }
    return 0;
}
static __inline unsigned fx_vram_collect(FX_VRAM *v,const FX_FENCES *q)
{
    unsigned i=0,n=0,j;
    if(!v || !v->ready || !q || q->quarantined) return 0;
    while(i<v->count) {
        FX_VRAM_BLOCK *b=&v->blocks[i];
        if(!b->retiring || !fx_fence_done(q,b->retireFence)) {++i;continue;}
        v->used-=b->bytes;
        for(j=i+1;j<v->count;++j) v->blocks[j-1]=v->blocks[j];
        --v->count;++n;
    }
    return n;
}
