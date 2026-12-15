#include "gtx570/init_gf110.h"
#include "gtx570/gf110_probe.h"
#include "gtx570/install_policy.h"
#include "check.h"
static FX_INIT simulate(bool identity,bool memory,bool routes,bool post,bool reset) {
    FX_INIT s{};
    if(fx_init_identity(&s,identity)) {
        fx_init_memory(&s,memory,1280,5);
        fx_init_board(&s,routes?2u:0u);
        fx_init_post(&s,post);
    }
    fx_init_finish(&s,reset);
    return s;
}
int main() {
    CHECK(ferrox_boot0_match(0x0c800000u));
    CHECK(!ferrox_boot0_match(0xffffffffu));
    auto warm=simulate(true,true,true,true,false);
    CHECK(warm.stage==FxInitWarmCandidate && warm.evidence==15u);
    auto noPost=simulate(true,true,true,false,false);
    CHECK(noPost.stage==FxInitPostUnavailable && noPost.evidence==7u);
    auto partial=simulate(true,false,false,true,false);
    CHECK(partial.stage==FxInitWarmCandidate && partial.evidence==9u);
    CHECK(simulate(false,true,true,true,false).stage==FxInitBlocked);
    auto reset=simulate(true,true,true,true,true);
    CHECK(reset.stage==FxInitReset && reset.evidence==0u);
    FX_INIT bad{};
    CHECK(!fx_init_post(&bad,1));
    CHECK(fx_init_finish(&bad,0)==FxInitBlocked);
    CHECK(fx_init_identity(nullptr,1)==0);
    FX_INIT wrong{};
    CHECK(fx_init_identity(&wrong,1));
    CHECK(fx_init_memory(&wrong,1,1536,6));
    CHECK(!(wrong.evidence&FxInitHasStockVram));
    CHECK(fx_install_recovery(true,true,false,true,false)==FxInstallNoChange);
    CHECK(fx_install_recovery(true,false,true,false,false)==FxInstallRestore);
    CHECK(fx_install_recovery(false,false,true,false,false)==FxInstallManualRecovery);
    CHECK(fx_install_recovery(true,true,false,false,false)==FxInstallManualRecovery);
    CHECK(fx_install_recovery(true,true,false,true,true)==FxInstallManualRecovery);
    CHECK(fx_install_recovery(true,false,false,false,false)==FxInstallManualRecovery);
    return 0;
}
