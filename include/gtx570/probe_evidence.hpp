#pragma once
#include "trace_reader.hpp"
#include "gf110_probe.h"
#include "display_gate.h"
#include "pcie_link.h"
#include "native_gf110.h"

namespace ferrox {
/* A diagnostic verdict is deliberately not a display/driver qualification.
 * Require a contiguous sequence beginning with Add, then one start, matching
 * identity, optional POST, and consistent result gates. Never trust a single
 * Code 10 or status value as evidence of hardware identification. */
enum class ProbeVerdict { incomplete, rejected, identity_only, identity_and_post, invalid };
struct ProbeEvidence {
    std::uint64_t last{};
    std::uint32_t step{},nativeSeen{},adapter{};
    unsigned memoryMiB{},partitions{},identityStatus{};
    bool removed{};
    bool linkOk{};
    unsigned linkGeneration{},linkWidth{};
    bool bad{},identity{},post{},result{};
    ProbeVerdict verdict{ProbeVerdict::incomplete};
    void accept(const TraceLine &t)
    {
        if(bad) return;
        const auto order=trace_order(last,t.seq);
        if(order!=TraceOrder::first && order!=TraceOrder::contiguous) {
            bad=true;verdict=ProbeVerdict::invalid;return;
        }
        last=t.seq;
        if(!adapter) adapter=t.id;
        if(!t.id || adapter!=t.id || removed) {bad=true;verdict=ProbeVerdict::invalid;return;}
        if(t.reset) {bad=true;verdict=ProbeVerdict::invalid;return;}
        if(result) {
            if(t.event==6 || t.event==7) return;
            if(t.event==8 && t.status==0) {removed=true;return;}
            bad=true;verdict=ProbeVerdict::invalid;return;
        }
        bool ok=false;
        if(step==0 && t.event==1 && t.status==0) {step=1;ok=true;}
        else if(step==1 && t.event==2 && t.status==0) {step=2;ok=true;}
        else if(step==2 && t.event==3) {
            identityStatus=t.status;
            identity=t.status==0 && ferrox_pci_match(FERROX_VENDOR,t.x,3) &&
                ferrox_boot0_match(t.y);
            if(t.status==0 && !identity) {bad=true;verdict=ProbeVerdict::invalid;return;}
            step=3;ok=true;
        } else if(step==3 && t.event==21) {
            ok=!nativeSeen && t.status==identityStatus && !t.y &&
               (identity?t.x==8u:t.x<8u);
            nativeSeen|=1u<<11;
        } else if(step==3 && identity && t.event>=10 && t.event<=20) {
            // Native observations are optional, but a duplicate singleton,
            // impossible successful value or nonzero failed value is invalid.
            const unsigned bit=1u<<(t.event-10u);
            ok=t.event==13 || !(nativeSeen&bit);
            nativeSeen|=bit;
            if(t.event==10 && t.status==0)
                ok=ok && t.x && t.x<=24576 && !(t.x%64) && t.y && t.y<=6;
            if(t.event==10 && ok && !t.status) {
                memoryMiB=t.x;
                partitions=t.y;
            }
            if(t.event==19 && !t.status)
                ok=ok && (t.x || t.y) && t.x<=4000000u && t.y<=4000000u;
            if(t.event==20) {
                unsigned slots=t.y&255u;
                ok=ok && (nativeSeen&1u) && (t.status==0)==(partitions!=0);
                if(!t.status) {
                    ok=ok && slots && slots<=6 && t.y<=0x106u && !(t.y&~0x1ffu) &&
                        t.x<(1u<<slots);
                    unsigned active=0;
                    for(unsigned i=0;ok && i<slots;++i)
                        if(!(t.x&(1u<<i))) ++active;
                    ok=ok && active==partitions &&
                       (!(t.y&256u) || (memoryMiB==1280 && active==5));
                }
            }
            if(t.event==11 && t.status==0)
                ok=ok && t.x && t.x<=150 && !t.y;
            if(t.event==12 && t.status==0)
                ok=ok && t.x<=65535 && t.y;
            if(t.event>=10 && t.event<=12 && t.status!=0)
                ok=ok && !t.x && !t.y;
            if(t.event>=16 && t.status!=0)ok=ok && !t.x && !t.y;
            if(t.event==16 && t.status==0)ok=ok && t.y<=255;
            if(t.event==17 && t.status==0)ok=ok && t.x!=~0u && t.y==(t.x&FX_GF110_ENGINE_MASK);
            if(t.event==18 && t.status==0)ok=ok && t.x>=512 && t.x<=255u*512u && !(t.x%512u);
            if(t.event==14 || t.event==15) {
                if(t.status==0)ok=ok && t.x>=1 && t.x<=2 && fx_pcie_width(t.y) && t.y<=16;
                else ok=ok && !t.x && !t.y;
                if(t.event==14){linkOk=t.status==0;linkGeneration=t.x;linkWidth=t.y;}
                else ok=ok && (nativeSeen&(1u<<4)) && (linkOk==(t.status==0)) &&
                    (!linkOk || (t.x>=linkGeneration && t.y>=linkWidth));
            }
        } else if(step==3 && identity && t.event==4) {
            post=t.status==0 && t.x && t.y && t.x<=16384 && t.y<=16384;
            if(t.status==0 && !post) {bad=true;verdict=ProbeVerdict::invalid;return;}
            step=4;ok=true;
        } else if((step==3 || step==4) && t.event==5) {
            unsigned expected=(identity?static_cast<unsigned>(FxGateIdentity):0u)|
                (post?static_cast<unsigned>(FxGatePost):0u);
            ok=(((nativeSeen>>4)&3u)==0u || ((nativeSeen>>4)&3u)==3u) && t.status!=0 && t.x==expected && t.y==fx_display_missing(expected) &&
                (!identity || step==4);
            if(ok) {
                result=true;
                verdict=post?ProbeVerdict::identity_and_post:
                    identity?ProbeVerdict::identity_only:ProbeVerdict::rejected;
            }
        }
        if(!ok) {bad=true;verdict=ProbeVerdict::invalid;}
    }
};
inline const char *probe_verdict_name(ProbeVerdict v)
{
    switch(v) {
    case ProbeVerdict::identity_only:return "GF110 identity observed; POST not validated";
    case ProbeVerdict::identity_and_post:return "GF110 identity and read-only POST observed";
    case ProbeVerdict::rejected:return "diagnostic rejected before identity validation";
    case ProbeVerdict::invalid:return "inconsistent or incomplete capture; do not qualify";
    default:return "incomplete capture";
    }
}
}
