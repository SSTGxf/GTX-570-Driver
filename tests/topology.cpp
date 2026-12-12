#include "gtx570/topology.h"
#include "check.h"
#include "fixtures.h"

// Synthetic 512-byte legacy ROM with two encoder routes on one DVI-I jack
// plus a separate HDMI-C output. These are not GTX 570 board assignments.
static Sample board()
{
    Sample b{};
    b[0]=0x55; b[1]=0xaa; b[2]=1; b[0x18]=64;
    memcpy(b.data()+64,"PCIR",4);
    b[68]=0xde; b[69]=0x10; b[70]=0x81; b[71]=0x10;
    b[74]=24; b[79]=3; b[80]=1;
    b[0x36]=96;
    b[96]=0x40; b[97]=27; b[98]=3; b[99]=8;
    b[100]=160; b[102]=0xcb; b[103]=0xbd; b[104]=0xdc; b[105]=0x4e;
    b[116]=192;
    b[123]=0; b[124]=3; b[131]=2; b[132]=3;
    b[139]=0x12; b[140]=0x12;
    for (int pos: {160,192}) {
        b[pos]=0x40; b[pos+1]=5; b[pos+2]=2; b[pos+3]=4;
    }
    b[168]=5; b[172]=5;
    b[197]=0x30; b[201]=0x63;
    checksum(b.data(),512);
    return b;
}

int main()
{
    auto b=board();
    FX_TOPOLOGY t{};
    FX_EDID e{};
    auto discover=[&] { checksum(b.data(),512); return fx_discover(&t,b.data(),512,0x1081); };
    CHECK(discover() && t.count==2);
    b[106]=220; b[220]=0x40; b[221]=4; b[222]=1; b[223]=4;
    b[224]=9; b[225]=7; b[227]=0x20; b[202]=0x10; b[169]=0x72;
    CHECK(discover() && t.targets[1].hpdValid && t.targets[1].gpio==9);
    CHECK(t.targets[1].activeHigh && t.targets[1].bus==2 && t.targets[1].speed==7);
    b[202]=0x30; CHECK(discover() && !t.targets[1].hpdValid);
    CHECK(t.targets[0].connector==FxDvi && t.targets[0].routes==5);
    CHECK(t.targets[1].connector==FxHdmi && t.targets[1].port==1);
    CHECK(!fx_target(&t,2) && !fx_monitor(&t,~0u));
    auto *m=fx_monitor(&t,1);
    CHECK(m && m->link==FxUnobserved && !m->bytes);
    auto edid=extended();
    CHECK(fx_observe(m,FxConnected,edid.data(),256,&e));
    CHECK(m->link==FxConnected && m->bytes==256);
    CHECK(!fx_candidate_mode(&t,m,&e));
    t.sourceWidth=1920; t.sourceHeight=1080;
    auto mode=fx_candidate_mode(&t,m,&e);
    CHECK(mode && mode->pixelHz==148500000);
    edid[20]=0x80;
    checksum(edid.data());
    CHECK(fx_observe(m,FxConnected,edid.data(),256,&e));
    CHECK(!fx_candidate_mode(&t,m,&e));
    unsigned char result[128]{};
    CHECK(fx_read_descriptor(m,128,128,result));
    CHECK(!memcmp(result,edid.data()+128,128));
    CHECK(fx_read_descriptor(m,255,1,result));
    CHECK(!fx_read_descriptor(m,255,2,result));
    CHECK(!fx_read_descriptor(m,~0u,1,result));
    CHECK(!fx_read_descriptor(m,1,~0u,result));
    CHECK(!fx_read_descriptor(m,1,1,nullptr));
    edid[0]=1;
    CHECK(!fx_observe(m,FxConnected,edid.data(),256,&e) && !m->bytes);
    CHECK(!fx_read_descriptor(m,0,1,result));
    CHECK(fx_observe(m,FxDisconnected,nullptr,0,&e) && m->link==FxDisconnected);
    CHECK(!fx_discover(&t,b.data(),512,0x1086) && !t.count);
    for (unsigned n=0;n<512;++n) CHECK(!fx_discover(&t,b.data(),n,0x1081));
    b=board(); b[55]=255; CHECK(!discover());
    b=board(); b[102]=0; CHECK(!discover());
    b=board(); b[98]=255; CHECK(!discover());
    b=board(); b[116]=160; CHECK(!discover());
    b=board(); b[139]=0x32; CHECK(!discover());
    b=board(); b[140]=0x32; CHECK(!discover());
    b=board(); b[131]=0x12; CHECK(!discover());
    b=board(); b[201]=0x60; CHECK(!discover() && !t.count);
    b=board(); b[172]=0; CHECK(!discover());
    b=board(); b[511]^=1; CHECK(!fx_discover(&t,b.data(),512,0x1081));
    return 0;
}
