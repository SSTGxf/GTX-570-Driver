#pragma once
#include "trace_reader.hpp"
#include "gf110_probe.h"
#include "display_gate.h"

namespace ferrox {
/* A diagnostic verdict is deliberately not a display/driver qualification.
 * Require a contiguous sequence beginning with Add, then one start, matching
 * identity, optional POST, and consistent result gates. Never trust a single
 * Code 10 or status value as evidence of hardware identification. */
enum class ProbeVerdict { incomplete, rejected, identity_only, identity_and_post, invalid };
struct ProbeEvidence {
    std::uint64_t last{};
    std::uint32_t step{};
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
        if(t.reset) {bad=true;verdict=ProbeVerdict::invalid;return;}
        if(result) {
            if(t.event==6 || t.event==7 || t.event==8) return;
            bad=true;verdict=ProbeVerdict::invalid;return;
        }
        bool ok=false;
        if(step==0 && t.event==1 && t.status==0) {step=1;ok=true;}
        else if(step==1 && t.event==2 && t.status==0) {step=2;ok=true;}
        else if(step==2 && t.event==3) {
            identity=t.status==0 && ferrox_pci_match(FERROX_VENDOR,t.x,3) &&
                ferrox_boot0_match(t.y);
            if(t.status==0 && !identity) {bad=true;verdict=ProbeVerdict::invalid;return;}
            step=3;ok=true;
        } else if(step==3 && identity && t.event>=10 && t.event<=13) {
            ok=true; // Optional native observations do not qualify display gates.
        } else if(step==3 && identity && t.event==4) {
            post=t.status==0 && t.x && t.y && t.x<=16384 && t.y<=16384;
            if(t.status==0 && !post) {bad=true;verdict=ProbeVerdict::invalid;return;}
            step=4;ok=true;
        } else if((step==3 || step==4) && t.event==5) {
            unsigned expected=(identity?static_cast<unsigned>(FxGateIdentity):0u)|
                (post?static_cast<unsigned>(FxGatePost):0u);
            ok=t.status!=0 && t.x==expected && t.y==fx_display_missing(expected) &&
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
