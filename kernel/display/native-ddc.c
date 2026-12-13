/* Compiled WDK candidate, deliberately not linked into the diagnostic SYS.
 * Caller must own an already verified writable mapping of BAR0 page 0xe000
 * and a nonhybrid DCB pad, and hold the adapter lifetime/mutex. The native
 * register format is G94/NV50 dedicated DDC port; no arbitrary write API.
 * See docs/NATIVE-GF110.md. This is not qualified for physical use. */
#include <ntddk.h>
#include "../../include/gtx570/ddc_wire.h"
typedef struct {
    volatile ULONG *port;
    volatile LONG *reset;
    ULONGLONG base,freq;
} FERROX_DDC_PORT;
static int PortDrive(void *c,unsigned scl,unsigned sda)
{
    FERROX_DDC_PORT *p=(FERROX_DDC_PORT *)c;
    if(scl>1 || sda>1 || InterlockedCompareExchange(p->reset,0,0))return 0;
    WRITE_REGISTER_ULONG(p->port,4u|scl|(sda<<1));
    return 1;
}
static int PortSense(void *c)
{
    FERROX_DDC_PORT *p=(FERROX_DDC_PORT *)c;
    ULONG v;
    if(InterlockedCompareExchange(p->reset,0,0))return -1;
    v=READ_REGISTER_ULONG(p->port);
    return v==0xffffffffu?-1:(int)(v&3u);
}
static unsigned long long PortClock(void *c)
{
    FERROX_DDC_PORT *p=(FERROX_DDC_PORT *)c;
    LARGE_INTEGER t=KeQueryPerformanceCounter(NULL);
    ULONGLONG delta;
    if(t.QuadPart<0 || (ULONGLONG)t.QuadPart<p->base)return ~0ull;
    delta=(ULONGLONG)t.QuadPart-p->base;
    if(delta>p->freq)return 1000000ull;
    return delta*1000000ull/p->freq;
}
static void PortPause(void *c,unsigned us)
{
    UNREFERENCED_PARAMETER(c);
    KeStallExecutionProcessor(us);
}
/* No caller in current driver. On failure the future owner must quarantine
 * the pad and retain any necessary cleanup state. No automatic retry. */
_IRQL_requires_(PASSIVE_LEVEL)
int FerroxReadQualifiedDdc(volatile ULONG *page,unsigned bus,
    volatile LONG *reset,int exclusiveQualified,FX_I2C_MSG *messages,
    unsigned count,unsigned speed,unsigned timeout)
{
    static const unsigned offsets[]={0x138u,0x150u,0x168u,0x180u};
    FERROX_DDC_PORT p;
    FX_DDC_WIRE io;
    LARGE_INTEGER frequency,base;
    if(!page || !reset || !exclusiveQualified || bus>=RTL_NUMBER_OF(offsets) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL || InterlockedCompareExchange(reset,0,0))return -1;
    base=KeQueryPerformanceCounter(&frequency);
    if(base.QuadPart<0 || frequency.QuadPart<=0 ||
       frequency.QuadPart>1000000000000ll)return -1;
    p.port=page+offsets[bus]/4u;p.reset=reset;
    p.base=(ULONGLONG)base.QuadPart;p.freq=(ULONGLONG)frequency.QuadPart;
    io.context=&p;io.drive=PortDrive;io.sense=PortSense;io.nowUs=PortClock;io.pauseUs=PortPause;
    return fx_ddc_wire_transfer(&io,messages,count,speed,timeout);
}
