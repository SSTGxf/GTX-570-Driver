#include "gtx570/framebuffer.h"
#include "check.h"

static unsigned char memory[8192];
static unsigned maps, unmaps;
static bool fail;
static void *map(unsigned long long start, unsigned size)
{
    ++maps;
    if (fail || start != 0x100001000ull || size > sizeof memory) return nullptr;
    return memory;
}
static void unmap(void *ptr, unsigned length)
{
    if (ptr == memory && length == 4100) ++unmaps;
}

int main()
{
    FX_FRAME f{};
    FX_POST post{{1, 1025, 4, FxBgra}, 0x100001000ull, ~0u, 0};
    FERROX_RANGE r[] = {{0x100000000ull, 12288, 0, 1}, {0x100001000ull, 8192, 0, 1}};
    auto attach = [&](unsigned count = 1) {
        return fx_frame_attach(&f, &post, r, count, map, unmap);
    };
    post.layout.width = 0; CHECK(!attach());
    post.layout.width = ~0u; CHECK(!attach());
    post.layout.width = 1;
    post.layout.height = ~0u; CHECK(!attach());
    post.layout.height = 0; CHECK(!attach());
    post.layout.height = 1025;
    post.layout.pitch = 0xfffffffcu; CHECK(!attach());
    post.layout.pitch = 5; CHECK(!attach());
    post.layout.pitch = 4;
    post.layout.format = FxUnknownPixel; CHECK(!attach());
    post.layout.format = FxBgra;
    post.physical = FERROX_PA_MAX - 4095; CHECK(!attach());
    post.physical = 0; CHECK(!attach());
    post.physical = 0x100001001ull; CHECK(!attach());
    post.physical = 0x100001000ull;
    CHECK(!attach(2));
    r[0].length = 12287; CHECK(!attach());
    r[0].length = 12288;
    r[0].registers = 1; CHECK(!attach());
    r[0].registers = 0;
    r[0].framebuffer = 0; CHECK(!attach());
    r[0].framebuffer = 1;
    CHECK(!maps);
    fail = true; CHECK(!attach() && !f.owned);
    fx_frame_detach(&f);
    CHECK(maps == 1 && !unmaps);
    fail = false; CHECK(attach());
    CHECK(f.owned && !f.writable && f.pixels == memory && f.bytes == 4100);
    CHECK(!attach() && maps == 2);
    fx_frame_detach(&f);
    fx_frame_detach(&f);
    CHECK(!f.owned && !f.pixels && !f.bytes && unmaps == 1);
    return 0;
}
