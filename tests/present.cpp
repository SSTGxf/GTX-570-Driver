#include "gtx570/present.h"
#include "check.h"
#include <cstring>
int main()
{
    unsigned char dst[64], src[64], before[64];
    FX_LAYOUT l{4,4,16,FxBgrx};
    FX_FRAME f{}; f.post.layout=l; f.pixels=dst; f.bytes=64;
    f.owned=f.writable=f.committed=f.visible=1;
    for(unsigned i=0;i<64;++i) {dst[i]=(unsigned char)i;src[i]=0xaa;}
    std::memcpy(before,dst,64);
    FX_MOVE m{0,0,{1,1,4,4}};
    FX_RECT dirty{0,0,1,1};
    FX_RECT invalid{0,0,5,1};
    CHECK(!fx_present_batch(&f,src,64,l,&m,1,&invalid,1));
    CHECK(!std::memcmp(dst,before,64));
    CHECK(!fx_present_batch(&f,src,63,l,&m,1,&dirty,1));
    CHECK(!fx_present_batch(&f,src,64,l,&m,4097,&dirty,1));
    CHECK(fx_present_batch(&f,src,64,l,&m,1,&dirty,1));
    for(unsigned i=0;i<4;++i) CHECK(dst[i]==0xaa);
    for(unsigned y=1;y<4;++y) for(unsigned x=4;x<16;++x)
        CHECK(dst[y*16+x]==before[(y-1)*16+x-4]);
    std::memcpy(dst,before,64);
    FX_MOVE right{0,0,{1,0,4,1}};
    CHECK(fx_present_batch(&f,src,64,l,&right,1,nullptr,0));
    for(unsigned x=4;x<16;++x) CHECK(dst[x]==before[x-4]);
    std::memcpy(dst,before,64);
    FX_MOVE up{1,1,{0,0,3,3}};
    CHECK(fx_present_batch(&f,src,64,l,&up,1,nullptr,0));
    for(unsigned y=0;y<3;++y) for(unsigned x=0;x<12;++x)
        CHECK(dst[y*16+x]==before[(y+1)*16+x+4]);
    f.visible=0; CHECK(!fx_present_batch(&f,src,64,l,&m,1,&dirty,1));
    return 0;
}
