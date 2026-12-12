#include "gtx570/edid.h"
#include "check.h"
#include "fixtures.h"

int main()
{
    FX_EDID e{};
    auto b = sample();
    auto parse = [&] { checksum(b.data()); return fx_parse_edid(&e,b.data(),128); };
    CHECK(parse());
    CHECK(!strcmp(e.manufacturer,"ABC") && e.product==0x1234);
    CHECK(e.widthMm==520 && e.heightMm==290 && e.count==4);
    CHECK(e.modes[0].width==640 && e.modes[0].height==480 && e.modes[0].milliHz==60000);
    CHECK(e.modes[1].origin==FxEstablished && e.modes[1].interlaced);
    CHECK(e.modes[2].origin==FxStandard && e.modes[2].width==1280 && e.modes[2].height==1024);
    const auto &d=e.modes[3];
    CHECK(d.origin==FxDetailed && d.width==1920 && d.height==1080 && d.milliHz==60000);
    CHECK(d.totalX==2200 && d.totalY==1125 && d.pixelHz==148500000);
    CHECK(d.hOffset==88 && d.hSync==44 && d.vOffset==4 && d.vSync==5);
    b[39]=0; CHECK(parse() && e.modes[2].height==800);
    b[19]=2; CHECK(parse() && e.modes[2].height==1280);
    b=sample(); b[22]=0; CHECK(parse() && !e.widthMm && !e.heightMm);
    b=sample(); b[35]=b[36]=255; b[37]=128; CHECK(parse() && e.count==19);
    b=sample(); b[71]|=128; CHECK(parse() && d.interlaced && d.totalY==2251);
    CHECK(!fx_parse_edid(&e,nullptr,128));
    for (unsigned n=0;n<128;++n) CHECK(!fx_parse_edid(&e,b.data(),n));
    for (unsigned i=0;i<128;++i) {
        b=sample(); b[i]^=1;
        CHECK(!fx_parse_edid(&e,b.data(),128) && !e.count && !e.product);
    }
    b=sample(); b[7]=1; CHECK(!parse());
    b=sample(); b[8]=0; CHECK(!parse());
    b=sample(); b[19]=5; CHECK(!parse());
    b=sample(); b[38]=0; CHECK(!parse());
    b=sample(); b[63]=0; CHECK(!parse());
    b=sample(); b[64]=0xff; b[65]=0x0f; CHECK(!parse());
    b=sample(); b[74]=1; CHECK(!parse());
    b=sample(); b[75]=0xfd; b[77]=80; b[78]=40; CHECK(!parse());
    b=sample(); b[75]=0x80; CHECK(!parse());
    b=sample(); b[75]=0xfc; b[77]=1; CHECK(!parse());
    b=sample(); b[126]=255; CHECK(!parse());
    return 0;
}
