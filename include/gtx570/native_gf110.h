#pragma once
/* GF110 read-only register definitions. See docs/NATIVE-GF110.md for
 * provenance and qualification limits. No register writes or sensor setup.
 * No arbitrary user-controlled register offsets. */
typedef int (*FX_NATIVE_READ)(void *,unsigned,unsigned *);
typedef struct {void *context; FX_NATIVE_READ read;} FX_NATIVE_IO;
/* PMC master enable: observation only, not proof of firmware or engine readiness. */
#define FX_GF110_PMC_ENABLE 0x000200u
#define FX_GF110_ENGINE_MASK 0x400111c0u /* display, timer, graphics, FIFO, copy 0/1 */
#define FX_GF110_FBP_COUNT 0x022438u
#define FX_GF110_FBP_DISABLED 0x022554u
#define FX_GF110_FBPA_BASE 0x11020cu
#define FX_GF110_FUSE_GATE 0x022400u
#define FX_GF110_FUSE_ACCESS 0x021000u
#define FX_GF110_TEMP_FUSE 0x0212a8u
#define FX_GF110_TEMP_CTRL0 0x020008u
#define FX_GF110_TEMP_CTRL1 0x02000cu
#define FX_GF110_TEMP_VALUE 0x020400u
#define FX_GF110_FAN_CTRL 0x00e720u
#define FX_GF110_FAN_PERIOD 0x00e724u
#define FX_GF110_FAN_COUNT 0x00e728u
static __inline unsigned fx_gpio_register(unsigned line)
{
    static const unsigned regs[4]={0xe104u,0xe108u,0xe280u,0xe284u};
    return line<32?regs[line/8u]:0;
}
static __inline int fx_native_allowed(unsigned reg)
{
    switch(reg) {
    case 0xe104u:case 0xe108u:case 0xe280u:case 0xe284u:
    /* GF110 crystal strap, shared PLLs and GPC/memory clock tree only. */
    case 0x101000u:
    case 0x00e800u:case 0x00e804u:case 0x00e820u:case 0x00e824u:
    case 0x132000u:case 0x132004u:case 0x132020u:case 0x132024u:
    case 0x137000u:case 0x137004u:case 0x137100u:case 0x137250u:
    case 0x137120u:case 0x137140u:case 0x137160u:case 0x1371d0u:
    case 0x137300u:case 0x137310u:case 0x137320u:case 0x137330u:case 0x1373f0u:
    case FX_GF110_PMC_ENABLE:
    case FX_GF110_FBP_COUNT:case FX_GF110_FBP_DISABLED:
    case FX_GF110_FUSE_GATE:case FX_GF110_FUSE_ACCESS:case FX_GF110_TEMP_FUSE:
    case FX_GF110_TEMP_CTRL0:case FX_GF110_TEMP_CTRL1:case FX_GF110_TEMP_VALUE:
    case FX_GF110_FAN_CTRL:case FX_GF110_FAN_PERIOD:case FX_GF110_FAN_COUNT:
        return 1;
    default:
        return reg>=FX_GF110_FBPA_BASE && reg<=FX_GF110_FBPA_BASE+5u*4096u &&
            !((reg-FX_GF110_FBPA_BASE)&4095u);
    }
}
static __inline int fx_native_read(const FX_NATIVE_IO *io,unsigned reg,unsigned *v)
{
    unsigned sample=~0u;
    if(!io || !io->read || !v || !fx_native_allowed(reg) ||
       !io->read(io->context,reg,&sample) || sample==~0u)return 0;
    *v=sample;
    return 1;
}
/* Require two complete matching snapshots, including unrecognized bits.
 * Zero is a legitimate observation; all ones and unstable state are not. */
static __inline int fx_native_engines(const FX_NATIVE_IO *io,unsigned *raw,unsigned *enabled)
{
    unsigned a,b;
    if(!raw || !enabled)return 0;
    *raw=0;*enabled=0;
    if(!fx_native_read(io,FX_GF110_PMC_ENABLE,&a) ||
       !fx_native_read(io,FX_GF110_PMC_ENABLE,&b) || a!=b)return 0;
    *raw=a;*enabled=a&FX_GF110_ENGINE_MASK;return 1;
}
/* Return -1 for unavailable. Require GPIO configured as input; a pin
 * driven by the GPU is not a valid external HPD observation. */
static __inline int fx_native_gpio(const FX_NATIVE_IO *io,unsigned line)
{
    unsigned reg=fx_gpio_register(line),v,field;
    if(!reg || !fx_native_read(io,reg,&v)) return -1;
    field=(v>>((line%8u)*4u))&15u;
    if(field&2u) return -1;
    return (field&4u)?1:0;
}
/* Preserve the entire physical layout across samples. Two totals can
 * agree even when the disabled partition or individual sizes change. */
typedef struct {
    unsigned slots,disabled,mib[6],total,active;
} FX_VRAM_LAYOUT;

static __inline int fx_vram_layout(const FX_NATIVE_IO *io,FX_VRAM_LAYOUT *out)
{
    unsigned i;
    FX_VRAM_LAYOUT layout={0,0,{0},0,0};
    if(!out || !fx_native_read(io,FX_GF110_FBP_COUNT,&layout.slots) ||
       !layout.slots || layout.slots>6 ||
       !fx_native_read(io,FX_GF110_FBP_DISABLED,&layout.disabled)) return 0;
    for(i=0;i<layout.slots;++i) {
        unsigned size;
        if(layout.disabled&(1u<<i)) continue;
        if(!fx_native_read(io,FX_GF110_FBPA_BASE+i*4096u,&size) ||
           !size || size>4096u || size%64u) return 0;
        layout.mib[i]=size;
        layout.total+=size;
        ++layout.active;
    }
    if(!layout.active) return 0;
    *out=layout;
    return 1;
}

static __inline int fx_vram_stable(const FX_NATIVE_IO *io,FX_VRAM_LAYOUT *out)
{
    FX_VRAM_LAYOUT first,second;
    unsigned i;
    if(!out || !fx_vram_layout(io,&first) || !fx_vram_layout(io,&second) ||
       first.slots!=second.slots || first.disabled!=second.disabled) return 0;
    for(i=0;i<first.slots;++i)
        if(first.mib[i]!=second.mib[i]) return 0;
    *out=first;
    return 1;
}

static __inline int fx_vram_stock(const FX_VRAM_LAYOUT *layout)
{
    unsigned i,active=0;
    if(!layout || layout->slots>6 || layout->total!=1280 || layout->active!=5) return 0;
    for(i=0;i<layout->slots;++i) {
        if(layout->disabled&(1u<<i)) continue;
        if(layout->mib[i]!=256u) return 0;
        ++active;
    }
    return active==5;
}

static __inline int fx_native_vram_once(const FX_NATIVE_IO *io,unsigned *mib,unsigned *active)
{
    FX_VRAM_LAYOUT sample;
    if(!mib || !active || !fx_vram_layout(io,&sample)) return 0;
    *mib=sample.total;
    *active=sample.active;
    return 1;
}
static __inline int fx_native_vram(const FX_NATIVE_IO *io,unsigned *mib,unsigned *active)
{
    FX_VRAM_LAYOUT sample;
    if(!mib || !active || !fx_vram_stable(io,&sample)) return 0;
    *mib=sample.total;
    *active=sample.active;
    return 1;
}
/* A temperature reading is available only if firmware left fuse access
 * and sensor setup in the required state. Never enable either ourselves. */
static __inline int fx_native_temperature(const FX_NATIVE_IO *io,unsigned *degC)
{
    unsigned a,b,c,d,e,t;
    if(!degC || !fx_native_read(io,FX_GF110_FUSE_GATE,&a) || !(a&0x800u) ||
       !fx_native_read(io,FX_GF110_FUSE_ACCESS,&b) || !(b&1u) ||
       !fx_native_read(io,FX_GF110_TEMP_FUSE,&c) || c!=1u ||
       !fx_native_read(io,FX_GF110_TEMP_CTRL0,&d) || (d&0x80008000u)!=0x80000000u ||
       !fx_native_read(io,FX_GF110_TEMP_CTRL1,&e) || (e&0x80000003u) ||
       !fx_native_read(io,FX_GF110_TEMP_VALUE,&t) || !t || t>150u) return 0;
    *degC=t;return 1;
}
/* Raw tach counter and period only. Actual RPM needs a verified clock
 * reference and fan pulses/revolution; do not infer it from the counter. */
static __inline int fx_native_tach(const FX_NATIVE_IO *io,unsigned *count,unsigned *period)
{
    unsigned ctrl,ctrl2,p,t;
    if(!count || !period || !fx_native_read(io,FX_GF110_FAN_CTRL,&ctrl) ||
       (ctrl&3u)!=1u || !fx_native_read(io,FX_GF110_FAN_PERIOD,&p) || !p ||
       !fx_native_read(io,FX_GF110_FAN_COUNT,&t) ||
       !fx_native_read(io,FX_GF110_FAN_CTRL,&ctrl2) || ctrl!=ctrl2) return 0;
    *count=t&0xffffu;*period=p;return 1;
}
