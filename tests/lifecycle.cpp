#include "gtx570/lifecycle.h"
#include "check.h"
int main()
{
    FX_PHASE phase = FxAdded;
    CHECK(!fx_transition(nullptr, FxBegin));
    CHECK(!fx_transition(&phase, FxResume));
    CHECK(!fx_transition(&phase, FxFail));
    CHECK(fx_transition(&phase, FxBegin));
    CHECK(!fx_transition(&phase, FxBegin));
    CHECK(!fx_transition(&phase, FxRemove));
    CHECK(!fx_transition(&phase, FxSuspend));
    CHECK(phase == FxProbing);
    CHECK(fx_transition(&phase, FxFail) && phase == FxFailed);
    CHECK(fx_transition(&phase, FxBegin));
    CHECK(fx_transition(&phase, FxFail));
    CHECK(fx_transition(&phase, FxStop) && fx_transition(&phase, FxStop));
    CHECK(fx_transition(&phase, FxSuspend));
    CHECK(fx_transition(&phase, FxStop));
    CHECK(!fx_transition(&phase, FxBegin));
    CHECK(fx_transition(&phase, FxResume));
    CHECK(phase == FxStopped);
    CHECK(fx_transition(&phase, FxRemove));
    CHECK(!fx_transition(&phase, FxBegin));
    CHECK(!fx_transition(&phase, FxResume));
    CHECK(!fx_transition(&phase, FxRemove));
    return 0;
}
