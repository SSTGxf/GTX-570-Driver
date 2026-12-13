#include "gtx570/vidpn.h"
#include "check.h"
int main()
{
    FX_FIXED_PATH f{};
    FX_PATH_REQUEST p{0, 3, 1920, 1080, 7680, FxBgrx, 1, 1, 1, 1};
    CHECK(fx_path_supported(nullptr, nullptr, 0));
    CHECK(!fx_path_supported(&f, &p, 1));
    f.ready = 1; f.target = 3; f.layout = {1920,1080,7680,FxBgrx};
    CHECK(fx_path_supported(&f, &p, 1));
    CHECK(!fx_fixed_timing_valid(&f));
    f.pixelHz=148500000;f.totalX=2200;f.totalY=1125;
    CHECK(fx_fixed_timing_valid(&f));
    f.totalX=1919;CHECK(!fx_fixed_timing_valid(&f));f.totalX=2200;
    f.totalY=0xffffffffu;CHECK(!fx_fixed_timing_valid(&f));f.totalY=1125;
    CHECK(!fx_path_supported(&f, &p, 2));
    CHECK(!fx_path_supported(&f, nullptr, 1));
    p.source = 1; CHECK(!fx_path_supported(&f,&p,1)); p.source = 0;
    p.target = 4; CHECK(!fx_path_supported(&f,&p,1)); p.target = 3;
    p.pitch = 7684; CHECK(!fx_path_supported(&f,&p,1)); p.pitch = 7680;
    p.width = 1280; CHECK(!fx_path_supported(&f,&p,1)); p.width = 1920;
    p.format = FxBgra; CHECK(!fx_path_supported(&f,&p,1)); p.format = FxBgrx;
    p.identityRotation = 0; CHECK(!fx_path_supported(&f,&p,1)); p.identityRotation = 1;
    p.identityScaling = 0; CHECK(!fx_path_supported(&f,&p,1)); p.identityScaling = 1;
    p.defaultGamma = 0; CHECK(!fx_path_supported(&f,&p,1)); p.defaultGamma = 1;
    p.noProtection = 0; CHECK(!fx_path_supported(&f,&p,1));
    CHECK(!fx_fixed_path(&f,nullptr,nullptr,3,0,nullptr) && !f.ready);
    return 0;
}
