#pragma once
#include "native_gf110.h"

/* GF100 family clock selectors and coefficient fields, see docs/V059.md.
 * Sample only the selected branches. Validate every sampled register again
 * in reverse order so a mux switch or PLL change invalidates the reading. */
typedef struct {
    const FX_NATIVE_IO *io;
    unsigned count,offset[16],value[16];
} FX_CLOCK_SAMPLE;

static __inline int fx_clock_read(FX_CLOCK_SAMPLE *s,unsigned offset,unsigned *value)
{
    if(s->count>=16 || !fx_native_read(s->io,offset,value)) return 0;
    s->offset[s->count]=offset;
    s->value[s->count++]=*value;
    return 1;
}

static __inline unsigned fx_clock_pll(FX_CLOCK_SAMPLE *s,unsigned base,unsigned input,int shared)
{
    unsigned control,coef,n,m,p;
    unsigned long long rate;
    if(!input || !fx_clock_read(s,base,&control) || !(control&1u) ||
       !fx_clock_read(s,base+4u,&coef)) return 0;
    m=coef&255u;
    n=(coef>>8)&255u;
    p=shared?1u:((coef>>16)&63u);
    if(!m || !p || !n) return 0;
    rate=(unsigned long long)input*n/(m*p);
    return rate>0xffffffffull?0u:(unsigned)rate;
}

static __inline unsigned fx_clock_divide(unsigned input,unsigned control,int upper)
{
    unsigned divider;
    if(!(control&0x80000000u)) return input;
    divider=2u+((control>>(upper?8:0))&63u);
    return (unsigned)((unsigned long long)input*2u/divider);
}

static __inline unsigned fx_clock_source(FX_CLOCK_SAMPLE *s,unsigned mux,unsigned divider)
{
    unsigned select,strap,crystal,control,vco;
    if(!fx_clock_read(s,mux,&select)) return 0;
    if((select&3u)==1u) return 0;
    if((select&3u)==2u) return 100000u;
    if((select&0x30003u)==0x30000u) return 108000u;
    if(!fx_clock_read(s,0x101000u,&strap)) return 0;
    if(strap&0x400000u) crystal=(strap&64u)?25000u:27000u;
    else crystal=(strap&64u)?14318u:13500u;
    if(!(select&3u)) return crystal;
    vco=fx_clock_pll(s,(select&256u)?0xe820u:0xe800u,crystal,1);
    if(!vco || !fx_clock_read(s,divider,&control)) return 0;
    return fx_clock_divide(vco,control,(select&256u)!=0);
}

typedef enum { FxClockGpc, FxClockMemory } FX_CLOCK_DOMAIN;
static __inline unsigned fx_clock_khz(const FX_NATIVE_IO *io,FX_CLOCK_DOMAIN domain)
{
    FX_CLOCK_SAMPLE s={io,0,{0},{0}};
    unsigned select,rate,control,check;
    if(domain==FxClockGpc) {
        if(!fx_clock_read(&s,0x137100u,&select)) return 0;
        if(select&1u) {
            rate=fx_clock_source(&s,0x137120u,0x137140u);
            rate=fx_clock_pll(&s,0x137000u,rate,0);
        } else rate=fx_clock_source(&s,0x137160u,0x1371d0u);
        if(!rate || !fx_clock_read(&s,0x137250u,&control)) return 0;
        rate=fx_clock_divide(rate,control,(select&1u)!=0);
    } else if(domain==FxClockMemory) {
        if(!fx_clock_read(&s,0x1373f0u,&select)) return 0;
        if(select&2u) {
            rate=fx_clock_source(&s,0x137320u,0x137330u);
            rate=fx_clock_pll(&s,0x132020u,rate,0);
            rate=fx_clock_pll(&s,0x132000u,rate,0);
        } else rate=fx_clock_source(&s,0x137300u,0x137310u);
    } else return 0;
    /* Reject nonsensical readback; this ceiling is not a tuning target. */
    if(!rate || rate>4000000u) return 0;
    while(s.count) {
        --s.count;
        if(!fx_native_read(io,s.offset[s.count],&check) || check!=s.value[s.count]) return 0;
    }
    return rate;
}
