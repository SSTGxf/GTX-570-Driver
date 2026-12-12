#include "gtx570/vram.h"
#include "check.h"
int main()
{
    FX_VRAM v{};FX_VRAM_BLOCK a{},b{},c{};FX_FENCES q{};
    unsigned long long f=0;
    CHECK(!fx_vram_init(&v,1280ull<<20,32ull<<20,0));
    CHECK(fx_vram_init(&v,1280ull<<20,32ull<<20,1));
    CHECK(!fx_vram_init(&v,5ull<<30,0,1));
    CHECK(fx_vram_alloc(&v,1,4096,&a) && a.offset==(32ull<<20) && a.bytes==4096);
    CHECK(fx_vram_alloc(&v,4096,65536,&b) && b.offset%65536==0);
    CHECK(!fx_vram_alloc(&v,~0ull,4096,&c));
    CHECK(!fx_vram_alloc(&v,4096,8191,&c));
    CHECK(!fx_vram_alloc(&v,1280ull<<20,4096,&c));
    CHECK(fx_fence_issue(&q,&f));
    CHECK(!fx_vram_retire(&v,a.id,&q,f+1));
    CHECK(fx_vram_retire(&v,a.id,&q,f));
    CHECK(!fx_vram_retire(&v,a.id,&q,f));
    CHECK(!fx_vram_collect(&v,&q));
    CHECK(fx_fence_complete(&q,f));
    q.quarantined=1; CHECK(!fx_vram_collect(&v,&q)); q.quarantined=0;
    CHECK(fx_vram_collect(&v,&q)==1 && v.used==4096);
    CHECK(fx_vram_alloc(&v,4096,4096,&c) && c.offset==a.offset && c.id!=a.id);
    FX_VRAM mod{}; CHECK(fx_vram_init(&mod,5ull<<30,0,1));
    CHECK(fx_vram_alloc(&mod,4ull<<30,4096,&a) && a.bytes==(4ull<<30));
    return 0;
}
