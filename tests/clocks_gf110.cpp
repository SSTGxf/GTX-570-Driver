#include "gtx570/clocks_gf110.h"
#include "check.h"
#include <map>

struct Registers {
    std::map<unsigned,unsigned> values;
    unsigned change{},hits{};
    static int read(void *ctx,unsigned offset,unsigned *out) {
        auto &r=*static_cast<Registers*>(ctx);
        auto it=r.values.find(offset);
        if(it==r.values.end()) return 0;
        *out=it->second;
        if(offset==r.change && ++r.hits==2) *out^=1u;
        return 1;
    }
};

int main() {
    Registers r;
    FX_NATIVE_IO io{&r,Registers::read};
    auto &m=r.values;
    CHECK(!fx_clock_khz(&io,FxClockGpc));
    m[0x137100]=0;
    m[0x137160]=2;
    m[0x137250]=0x80000002;
    CHECK(fx_clock_khz(&io,FxClockGpc)==50000);
    m[0x137160]=0x30000;
    CHECK(fx_clock_khz(&io,FxClockGpc)==54000);
    m[0x137160]=1;
    CHECK(!fx_clock_khz(&io,FxClockGpc));
    m[0x137100]=1;
    m[0x137120]=0;
    m[0x101000]=0x400000;
    m[0x137000]=1;
    m[0x137004]=0x13c01;
    m[0x137250]=0x80000200;
    CHECK(fx_clock_khz(&io,FxClockGpc)==810000);
    for(unsigned offset:{0x137100u,0x137120u,0x101000u,0x137000u,0x137004u,0x137250u}) {
        r.change=offset;
        r.hits=0;
        CHECK(!fx_clock_khz(&io,FxClockGpc));
    }
    r.change=0;
    // The preceding /2 stage brings even the maximum coefficient below
    // the output ceiling. Bypass it to exercise final-rate rejection.
    m[0x137004]=0x1ff01;
    CHECK(fx_clock_khz(&io,FxClockGpc)==3442500);
    m[0x137250]=0;
    for(unsigned invalid:{0x13c00u,0x3c01u,0x10001u,~0u,0x1ff01u}) {
        m[0x137004]=invalid;
        CHECK(!fx_clock_khz(&io,FxClockGpc));
    }
    m[0x1373f0]=0;
    m[0x137300]=0x103;
    m[0x137310]=0x80000400;
    m[0xe820]=1;
    m[0xe824]=0x6401;
    CHECK(fx_clock_khz(&io,FxClockMemory)==900000);
    m[0x1373f0]=2;
    m[0x137320]=2;
    m[0x132020]=1;
    m[0x132024]=0x10402;
    m[0x132000]=1;
    m[0x132004]=0x10902;
    CHECK(fx_clock_khz(&io,FxClockMemory)==900000);
    m[0x132020]=0;
    CHECK(!fx_clock_khz(&io,FxClockMemory));
    CHECK(!fx_native_allowed(0x132008));
    CHECK(!fx_native_allowed(0x137104));

    m[FX_GF110_FBP_COUNT]=6;
    m[FX_GF110_FBP_DISABLED]=1;
    for(unsigned i=0;i<6;++i) m[FX_GF110_FBPA_BASE+i*4096]=256;
    FX_VRAM_LAYOUT layout{};
    CHECK(fx_vram_stable(&io,&layout) && fx_vram_stock(&layout));
    m[FX_GF110_FBPA_BASE+4096]=192;
    m[FX_GF110_FBPA_BASE+8192]=320;
    CHECK(fx_vram_stable(&io,&layout) && !fx_vram_stock(&layout));
    CHECK(layout.total==1280 && layout.active==5);
    unsigned pass=0;
    FX_NATIVE_IO swapped{&pass,[](void *ctx,unsigned offset,unsigned *out) {
        auto &iteration=*static_cast<unsigned*>(ctx);
        if(offset==FX_GF110_FBP_COUNT) {++iteration;*out=6;}
        else if(offset==FX_GF110_FBP_DISABLED) *out=iteration;
        else *out=256;
        return 1;
    }};
    CHECK(!fx_vram_stable(&swapped,&layout));
    return 0;
}
