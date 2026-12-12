#pragma once
/* Offline GF100 method packet serializer. Not a command security validator.
 * Reference: Envytools GF100 DMA pusher format, Mesa nvc0 method packet
 * headers. No submission, object binding, DMA addresses or MMIO. */
typedef enum { FxInc=1, FxNonInc=3, FxIncOnce=5 } FX_PACKET_KIND;
typedef struct { unsigned *words; unsigned capacity, used; } FX_PUSH;

static __inline int fx_packet_header(FX_PACKET_KIND kind,unsigned sub,
    unsigned method,unsigned count,unsigned *header)
{
    unsigned steps;
    if (!header || sub>7 || method>0x3ffc || (method&3) ||
        !count || count>0x1fff ||
        (kind!=FxInc && kind!=FxNonInc && kind!=FxIncOnce)) return 0;
    steps=kind==FxInc ? count-1 : kind==FxIncOnce && count>1 ? 1 : 0;
    if (steps>(0x3ffcu-method)/4u) return 0;
    *header=((unsigned)kind<<29)|(count<<16)|(sub<<13)|(method>>2);
    return 1;
}

/* Caller owns nonoverlapping host buffers. No mutation on error. */
static __inline int fx_push_methods(FX_PUSH *p,FX_PACKET_KIND kind,unsigned sub,
    unsigned method,const unsigned *data,unsigned count)
{
    unsigned header,i;
    if (!p || !p->words || !data || p->used>p->capacity ||
        !fx_packet_header(kind,sub,method,count,&header) ||
        p->capacity-p->used<count+1) return 0;
    p->words[p->used++]=header;
    for(i=0;i<count;++i) p->words[p->used++]=data[i];
    return 1;
}

/* Syntactic validation only. Never permits untrusted GPU submission. */
static __inline int fx_push_shape(const unsigned *words,unsigned count)
{
    unsigned pos=0;
    if (!words || !count) return 0;
    while(pos<count) {
        unsigned w=words[pos++],n=(w>>16)&0x1fffu,check;
        if ((w&0x1000u) || !fx_packet_header((FX_PACKET_KIND)(w>>29),
            (w>>13)&7u,(w&0xfffu)*4u,n,&check) || w!=check || n>count-pos) return 0;
        pos+=n;
    }
    return 1;
}
