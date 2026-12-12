#include "gtx570/shadow_display.h"
#include "check.h"
#include <cstring>
int main()
{
    FX_SHADOW_DISPLAY s{}; FX_FIXED_PATH f{};
    f.ready=1;f.target=1;f.layout={4,4,20,FxBgrx};
    FX_PATH_REQUEST p{0,1,4,4,20,FxBgrx,1,1,1,1};
    FX_LAYOUT srcLayout{4,4,16,FxBgrx};
    unsigned char src[64],storage[88],before[88];
    std::memset(src,0x11,sizeof(src));std::memset(storage,0x55,sizeof(storage));
    FX_RECT dirty{1,1,2,2}; FX_MOVE move{0,0,{1,1,4,4}};
    CHECK(!fx_shadow_open(&s,&f,storage+4,79));
    CHECK(fx_shadow_open(&s,&f,storage+4,80));
    CHECK(!fx_shadow_open(&s,&f,storage+4,80));
    CHECK(!fx_shadow_present(&s,src,64,srcLayout,nullptr,0,&dirty,1));
    CHECK(fx_shadow_commit(&s,&p,1) && fx_shadow_visible(&s,1));
    CHECK(fx_shadow_present(&s,src,64,srcLayout,nullptr,0,&dirty,1));
    CHECK(s.initialized && storage[4]==0x11 && storage[79]==0x11);
    CHECK(storage[0]==0x55 && storage[20]==0x55 && storage[84]==0x55);
    src[20]=0x77;
    CHECK(fx_shadow_present(&s,src,64,srcLayout,&move,1,&dirty,1));
    CHECK(storage[28]==0x77);
    CHECK(fx_shadow_visible(&s,0) && !s.initialized);
    CHECK(fx_shadow_visible(&s,1));
    std::memset(src,0x22,sizeof(src));
    CHECK(fx_shadow_present(&s,src,64,srcLayout,nullptr,0,nullptr,0));
    CHECK(storage[4]==0x22 && storage[28]==0x22);
    std::memcpy(before,storage,sizeof(storage));
    fx_shadow_quarantine(&s);
    CHECK(!fx_shadow_present(&s,src,64,srcLayout,nullptr,0,&dirty,1));
    CHECK(!fx_shadow_commit(&s,&p,1));
    CHECK(!std::memcmp(before,storage,sizeof(storage)));
    fx_shadow_close(&s);CHECK(!s.shadow.pixels);
    return 0;
}
