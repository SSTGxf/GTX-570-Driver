#pragma once
#include "ddc.h"
/* E-DDC transaction engine for an exclusive, already qualified open-drain
 * hardware port. Drive args are release (1) or pull low (0); sense returns
 * SCL in bit 0 and SDA in bit 1, -1 on error. Clock is monotonic microseconds.
 * The backend must reject reset/removal and never drive high push-pull. */
typedef struct {
    void *context;
    int (*drive)(void *,unsigned,unsigned);
    int (*sense)(void *);
    unsigned long long (*nowUs)(void *);
    void (*pauseUs)(void *,unsigned);
} FX_DDC_WIRE;
typedef struct {
    const FX_DDC_WIRE *io;
    unsigned long long start,last,budget;
    unsigned half;
} FX_WIRE_TX;
static __inline int fx_wire_time(FX_WIRE_TX *t)
{
    unsigned long long now=t->io->nowUs(t->io->context);
    if(now<t->last || now<t->start || now-t->start>=t->budget) return 0;
    t->last=now;return 1;
}
static __inline int fx_wire_drive(FX_WIRE_TX *t,unsigned scl,unsigned sda)
{
    if(!fx_wire_time(t) || !t->io->drive(t->io->context,scl,sda)) return 0;
    t->io->pauseUs(t->io->context,t->half);
    return fx_wire_time(t);
}
static __inline int fx_wire_raise(FX_WIRE_TX *t,unsigned sda,unsigned *bit)
{
    unsigned i;
    if(!fx_wire_drive(t,1,sda))return 0;
    /* Bound clock stretching independently of overall deadline. */
    for(i=0;i<200;++i) {
        int s=t->io->sense(t->io->context);
        if(s<0 || s>3 || !fx_wire_time(t))return 0;
        if(s&1) {*bit=(unsigned)(s>>1)&1u;return 1;}
        t->io->pauseUs(t->io->context,t->half);
    }
    return 0;
}
static __inline int fx_wire_start(FX_WIRE_TX *t,int repeated)
{
    unsigned bit;
    if(repeated && !fx_wire_drive(t,0,1))return 0;
    return fx_wire_raise(t,1,&bit) && bit &&
        fx_wire_drive(t,1,0) && fx_wire_drive(t,0,0);
}
static __inline int fx_wire_out(FX_WIRE_TX *t,unsigned bit)
{
    unsigned observed;
    return fx_wire_drive(t,0,bit) && fx_wire_raise(t,bit,&observed) &&
        observed==bit && fx_wire_drive(t,0,bit);
}
static __inline int fx_wire_in(FX_WIRE_TX *t,unsigned *bit)
{
    return fx_wire_drive(t,0,1) && fx_wire_raise(t,1,bit) && fx_wire_drive(t,0,1);
}
static __inline int fx_wire_send(FX_WIRE_TX *t,unsigned byte)
{
    unsigned i,ack;
    for(i=0;i<8;++i) if(!fx_wire_out(t,(byte>>(7u-i))&1u)) return 0;
    return fx_wire_in(t,&ack) && !ack;
}
static __inline int fx_wire_receive(FX_WIRE_TX *t,unsigned char *byte,int last)
{
    unsigned i,bit,v=0;
    for(i=0;i<8;++i) {
        if(!fx_wire_in(t,&bit))return 0;
        v=(v<<1)|bit;
    }
    if(!fx_wire_out(t,last?1u:0u))return 0;
    *byte=(unsigned char)v;return 1;
}
static __inline int fx_wire_stop(FX_WIRE_TX *t)
{
    unsigned bit;
    return fx_wire_drive(t,0,0) && fx_wire_raise(t,0,&bit) && !bit &&
        fx_wire_drive(t,1,1) && t->io->sense(t->io->context)==3 && fx_wire_time(t);
}
/* Exactly the EDID read transactions emitted by fx_ddc_block. This is not
 * a general I2C interface. Never permit monitor writes except segment/offset. */
static __inline int fx_wire_messages(FX_I2C_MSG *m,unsigned count)
{
    if(!m || (count!=2 && count!=3))return 0;
    if(count==3) {
        if(m->address!=0x30 || m->read || m->length!=1 || !m->data || *m->data!=1)return 0;
        ++m;
    }
    return m->address==0x50 && !m->read && m->length==1 && m->data &&
        (*m->data==0 || *m->data==128) && m[1].address==0x50 &&
        m[1].read==1 && m[1].length==128 && m[1].data;
}
static __inline int fx_ddc_wire_transfer(const FX_DDC_WIRE *io,FX_I2C_MSG *m,
    unsigned count,unsigned kHz,unsigned timeoutMs)
{
    FX_WIRE_TX t;
    unsigned i,j;
    unsigned char bytes[128];
    if(!io || !io->drive || !io->sense || !io->nowUs || !io->pauseUs ||
       !fx_wire_messages(m,count) || (kHz!=60 && kHz!=100) ||
       !timeoutMs || timeoutMs>50 || io->sense(io->context)!=3)return -1;
    t.io=io;t.start=t.last=io->nowUs(io->context);t.budget=1000ull*timeoutMs;
    t.half=(500u+kHz-1u)/kHz;
    for(i=0;i<count;++i) {
        if(!fx_wire_start(&t,i!=0) ||
           !fx_wire_send(&t,(m[i].address<<1)|(unsigned)m[i].read))goto fail;
        if(m[i].read) {
            for(j=0;j<128;++j)
                if(!fx_wire_receive(&t,&bytes[j],j==127))goto fail;
        } else if(!fx_wire_send(&t,*m[i].data))goto fail;
    }
    if(!fx_wire_stop(&t))goto fail;
    memcpy(m[count-1].data,bytes,sizeof(bytes));
    return 128;
fail:
    /* Release the open-drain wires if the backend still owns the port.
     * No blind bus recovery pulses after arbitration loss/reset/timeout.
     * Caller must quarantine the pad after failure until separately reviewed. */
    (void)io->drive(io->context,1,1);
    return -1;
}
