#include "gtx570/edid.h"
#include "fixtures.h"
#include "check.h"
int main()
{
    auto b=extended();
    FX_EDID e{};
    auto parse = [&] { checksum(b.data()+128); return fx_parse_edid(&e,b.data(),256); };
    CHECK(parse() && e.extensions==1 && e.count==7 && e.skipped==1);
    CHECK(e.modes[4].origin==FxCtaVideo && e.modes[4].height==720);
    CHECK(e.modes[5].width==1920 && e.modes[6].pixelHz==148500000);
    for (unsigned n=128;n<256;++n) CHECK(!fx_parse_edid(&e,b.data(),n));
    b[255]^=1; CHECK(!fx_parse_edid(&e,b.data(),256));
    CHECK(!fx_parse_edid(&e,b.data(),513));
    b=extended(); b[130]=3; CHECK(!parse());
    b=extended(); b[130]=128; CHECK(!parse());
    b=extended(); b[132]=0x5f; CHECK(!parse());
    b=extended(); b[131]=2; CHECK(!parse());
    b=extended(); b[145]=0; CHECK(!parse());
    b=extended(); b[254]=255; CHECK(!parse());
    b=extended(); b[128]=0; CHECK(!parse());
    b=extended(); b[128]=0x70; CHECK(parse() && e.count==4 && e.skipped==1);
    b=extended(); b[126]=3; checksum(b.data());
    std::copy_n(b.data()+128,128,b.data()+256);
    std::copy_n(b.data()+128,128,b.data()+384);
    CHECK(fx_parse_edid(&e,b.data(),512) && e.extensions==3);
    b[511]^=1; CHECK(!fx_parse_edid(&e,b.data(),512) && !e.count);
    // Checksum-preserving mutations exercise descriptor and extension bounds.
    for (unsigned i=0;i<256;++i) {
        for (unsigned value=0;value<256;++value) {
            b=extended();
            b[i]=static_cast<unsigned char>(value);
            checksum(b.data()+(i/128)*128);
            int valid=fx_parse_edid(&e,b.data(),256);
            CHECK(valid ? e.count<=FX_MODE_LIMIT : !e.count);
        }
    }
    return 0;
}
