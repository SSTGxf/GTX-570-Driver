#include "gtx570/probe_evidence.hpp"
#include "check.h"
int main()
{
    using namespace ferrox;
    auto t=[](unsigned seq,unsigned event,unsigned status=0,unsigned x=0,unsigned y=0) {
        TraceLine a{};a.id=1;a.seq=seq;a.event=event;a.status=status;a.x=x;a.y=y;return a;
    };
    ProbeEvidence e;
    e.accept(t(1,1));e.accept(t(2,2));e.accept(t(3,3,0,0x1081,0x0c800000));
    e.accept(t(4,4,0,1920,1080));e.accept(t(5,5,0xc00000bb,3,0x1fc));
    CHECK(e.verdict==ProbeVerdict::identity_and_post);
    e.accept(t(6,6));CHECK(e.verdict==ProbeVerdict::identity_and_post);
    ProbeEvidence noPost;noPost.accept(t(1,1));noPost.accept(t(2,2));
    noPost.accept(t(3,3,0,0x1086,0x0c800000));
    noPost.accept(t(4,4,0xc00000a3));noPost.accept(t(5,5,0xc00000a3,1,0x1fe));
    CHECK(noPost.verdict==ProbeVerdict::identity_only);
    ProbeEvidence falseId;falseId.accept(t(1,1));falseId.accept(t(2,2));
    falseId.accept(t(3,3,0,0x1081,0xffffffff));
    CHECK(falseId.verdict==ProbeVerdict::invalid);
    ProbeEvidence gap;gap.accept(t(1,1));gap.accept(t(3,3));
    CHECK(gap.verdict==ProbeVerdict::invalid);
    ProbeEvidence fail;fail.accept(t(1,1));fail.accept(t(2,2));
    fail.accept(t(3,3,0xc00000bb));fail.accept(t(4,5,0xc00000bb,0,0x1ff));
    CHECK(fail.verdict==ProbeVerdict::rejected);
    ProbeEvidence forged;forged.accept(t(1,1));forged.accept(t(2,2));
    forged.accept(t(3,3,0,0x1081,0x0c800000));
    forged.accept(t(4,4,0xc00000a3));forged.accept(t(5,5,0,1,0x1fe));
    CHECK(forged.verdict==ProbeVerdict::invalid);
    auto identified=[&](){
        ProbeEvidence a;a.accept(t(1,1));a.accept(t(2,2));
        a.accept(t(3,3,0,0x1081,0x0c800000));return a;
    };
    auto validNative=identified();
    validNative.accept(t(4,10,0,1280,5));
    validNative.accept(t(5,11,0,42,0));
    validNative.accept(t(6,12,0,0,100));
    validNative.accept(t(7,4,0xc00000a3));
    validNative.accept(t(8,5,0xc00000a3,1,0x1fe));
    CHECK(validNative.verdict==ProbeVerdict::identity_only);
    auto link=identified();
    link.accept(t(4,14,0,1,8));link.accept(t(5,15,0,2,16));
    link.accept(t(6,4,0xc00000a3));link.accept(t(7,5,0xc00000a3,1,0x1fe));
    CHECK(link.verdict==ProbeVerdict::identity_only);
    auto inconsistentLink=identified();
    inconsistentLink.accept(t(4,14,0,2,16));inconsistentLink.accept(t(5,15,0,1,8));
    CHECK(inconsistentLink.verdict==ProbeVerdict::invalid);
    auto partialLink=identified();
    partialLink.accept(t(4,14,0,2,16));partialLink.accept(t(5,4,0xc00000a3));
    partialLink.accept(t(6,5,0xc00000a3,1,0x1fe));
    CHECK(partialLink.verdict==ProbeVerdict::invalid);
    auto engines=identified();
    engines.accept(t(4,16,0,0x15703842,0xa1));
    engines.accept(t(5,17,0,0x400011c1,0x400011c0));
    engines.accept(t(6,18,0,65536,0x12345678));
    engines.accept(t(7,4,0xc00000a3));engines.accept(t(8,5,0xc00000a3,1,0x1fe));
    CHECK(engines.verdict==ProbeVerdict::identity_only);
    auto wrongEngine=identified();wrongEngine.accept(t(4,17,0,0x1000,0));
    CHECK(wrongEngine.verdict==ProbeVerdict::invalid);
    auto wrongRom=identified();wrongRom.accept(t(4,18,0,513,0));
    CHECK(wrongRom.verdict==ProbeVerdict::invalid);
    auto duplicate=identified();duplicate.accept(t(4,10,0,1280,5));
    duplicate.accept(t(5,10,0,1280,5));
    CHECK(duplicate.verdict==ProbeVerdict::invalid);
    auto impossible=identified();impossible.accept(t(4,11,0,151,0));
    CHECK(impossible.verdict==ProbeVerdict::invalid);
    auto badFailed=identified();badFailed.accept(t(4,12,0xc00000a3,1,0));
    CHECK(badFailed.verdict==ProbeVerdict::invalid);
    validNative.accept(t(9,8));validNative.accept(t(10,6));
    CHECK(validNative.verdict==ProbeVerdict::invalid);
    return 0;
}
