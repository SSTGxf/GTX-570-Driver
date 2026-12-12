#include "gtx570/pushbuffer.h"
#include "check.h"
int main()
{
    unsigned w[8]={},d[]={0x12345678,0x87654321},h=0;
    FX_PUSH p{w,8,0};
    CHECK(fx_packet_header(FxInc,2,0x100,2,&h) && h==0x20024040u);
    CHECK(fx_push_methods(&p,FxInc,2,0x100,d,2));
    CHECK(p.used==3 && w[0]==h && w[1]==d[0] && w[2]==d[1]);
    CHECK(fx_push_methods(&p,FxNonInc,0,0x200,d,2));
    CHECK(p.used==6 && w[3]==0x60020080u && fx_push_shape(w,p.used));
    CHECK(!fx_push_shape(w,5));
    CHECK(!fx_push_methods(&p,FxInc,0,0,d,2) && p.used==6);
    CHECK(!fx_packet_header(FxInc,8,0,1,&h));
    CHECK(!fx_packet_header(FxInc,0,1,1,&h));
    CHECK(!fx_packet_header(FxInc,0,0x3ffc,2,&h));
    CHECK(fx_packet_header(FxNonInc,0,0x3ffc,2,&h));
    CHECK(!fx_packet_header(FxIncOnce,0,0x3ffc,2,&h));
    CHECK(!fx_packet_header(FxInc,0,0,0,&h));
    CHECK(!fx_packet_header(FxInc,0,0,0x2000,&h));
    w[0]|=0x1000; CHECK(!fx_push_shape(w,p.used));
    return 0;
}
