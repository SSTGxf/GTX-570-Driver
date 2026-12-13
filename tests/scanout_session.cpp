#include "gtx570/scanout_session.h"
#include "check.h"
int main()
{
    unsigned char aperture[64]{},cpu[64]{},src[64]{};
    FX_SCANOUT_SESSION s{};
    FX_FIXED_PATH fixed{};fixed.ready=1;fixed.target=1;
    fixed.layout={4,4,16,FxBgrx};fixed.pixelHz=1000;fixed.totalX=5;fixed.totalY=5;
    FX_PATH_REQUEST req{0,1,4,4,16,FxBgrx,1,1,1,1};
    CHECK(!fx_scanout_open(&s,&fixed,cpu,64));
    s.frame.post.layout=fixed.layout;s.frame.owned=s.frame.writable=1;
    s.frame.pixels=aperture;s.frame.bytes=64;
    CHECK(!fx_scanout_open(&s,&fixed,aperture,64));
    CHECK(!fx_scanout_open(&s,&fixed,cpu,63));
    CHECK(fx_scanout_open(&s,&fixed,cpu,64));
    CHECK(!fx_scanout_visible(&s,0,1));
    CHECK(fx_scanout_commit(&s,&req,1) && s.frame.committed);
    CHECK(!fx_scanout_visible(&s,1,1));
    CHECK(fx_scanout_visible(&s,0,1) && s.frame.visible);
    src[0]=42;
    CHECK(fx_shadow_present(&s.shadow,src,64,fixed.layout,nullptr,0,nullptr,0));
    CHECK(cpu[0]==42 && aperture[0]==0);
    CHECK(fx_scanout_visible(&s,0,0) && !s.frame.visible && !s.shadow.initialized);
    CHECK(fx_scanout_commit(&s,nullptr,0) && !s.frame.committed);
    CHECK(fx_scanout_commit(&s,&req,1));
    fx_scanout_quarantine(&s);
    CHECK(!s.frame.writable && !s.frame.visible && !s.frame.committed);
    CHECK(!fx_scanout_commit(&s,&req,1));
    fx_scanout_close(&s);
    CHECK(!s.frame.pixels && !s.shadow.shadow.pixels);
    fx_scanout_close(&s);
    return 0;
}
