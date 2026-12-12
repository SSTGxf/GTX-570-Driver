#include "gtx570/display_gate.h"
#include "check.h"
int main()
{
    CHECK(fx_display_missing(0)==FX_DISPLAY_REQUIRED);
    CHECK(fx_display_missing(FxGateIdentity|FxGatePost)==0x1fcu);
    for(unsigned bit=1;bit<=FxGateLab;bit<<=1)
        CHECK(!fx_display_ready(FX_DISPLAY_REQUIRED&~bit,0));
    CHECK(fx_display_ready(FX_DISPLAY_REQUIRED,0));
    CHECK(!fx_display_ready(FX_DISPLAY_REQUIRED,1));
    CHECK(fx_display_missing(~0u)==0);
    return 0;
}
