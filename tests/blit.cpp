#include "gtx570/framebuffer.h"
#include "check.h"
#include <algorithm>
#include <climits>
#include <cstring>
int main()
{
    unsigned char src[32], storage[48];
    std::fill_n(src, sizeof src, 0x92);
    std::fill_n(storage, sizeof storage, 0xcc);
    FX_FRAME f{};
    f.post.layout = {3, 2, 20, FxBgrx};
    f.pixels = storage + 4;
    f.bytes = 40;
    FX_LAYOUT layout{3, 2, 16, FxBgrx};
    auto copy = [&](FX_RECT rect, unsigned bytes = 32) {
        return fx_frame_copy(&f, src, bytes, layout, rect);
    };
    FX_RECT full{INT_MIN, INT_MIN, INT_MAX, INT_MAX};
    CHECK(!copy(full));
    f.owned = 1; CHECK(!copy(full));
    f.writable = 1; CHECK(!copy(full));
    f.committed = 1; CHECK(!copy(full));
    f.visible = 1; CHECK(!copy(full, 31));
    f.bytes = 39; CHECK(!copy(full));
    f.bytes = 40; layout.format = FxBgra; CHECK(!copy(full));
    layout.format = FxBgrx; layout.pitch = 8; CHECK(!copy(full));
    layout.pitch = 16; CHECK(!copy({2,1,1,2}));
    CHECK(copy({4,0,8,2}) && copy({0,-4,3,-1}));
    CHECK(copy({-1,1,2,INT_MAX}));
    for (unsigned i = 0; i < sizeof storage; ++i)
        CHECK(storage[i] == ((i >= 24 && i < 32) ? 0x92 : 0xcc));
    src[16] = 0x73;
    CHECK(copy(full));
    for (unsigned i = 0; i < sizeof storage; ++i) {
        bool pixel = (i >= 4 && i < 16) || (i >= 24 && i < 36);
        CHECK(storage[i] == (i == 24 ? 0x73 : pixel ? 0x92 : 0xcc));
    }
    return 0;
}
