#include "gtx570/firmware_display.h"
#include "check.h"
#include <cstring>
#include <vector>
static unsigned rows;
static void copyRow(void *d,const void *s,unsigned n){std::memcpy(d,s,n);++rows;}
int main()
{
    /* 8x4 surface with 8 padding bytes per row that must never change. */
    alignas(4) unsigned char fb[40*4];
    std::memset(fb,0xee,sizeof(fb));
    FX_FIRMWARE_DISPLAY d{};
    FX_FIXED_PATH path{};
    CHECK(!fx_firmware_path(&path,&d.frame) && !path.ready);
    CHECK(!fx_firmware_open(&d));
    d.frame.post.layout={8,4,40,FxBgrx};
    d.frame.pixels=fb;d.frame.bytes=160;d.frame.owned=1;
    CHECK(fx_firmware_path(&path,&d.frame));
    CHECK(path.firmware && path.target==FX_FIRMWARE_TARGET && path.layout.format==FxBgra);
    CHECK(!path.pixelHz && fx_fixed_timing_valid(&path));
    path.pixelHz=1;CHECK(!fx_fixed_timing_valid(&path));
    CHECK(fx_firmware_open(&d));

    const unsigned pitch=32;
    std::vector<unsigned char> src(pitch*4);
    for(std::size_t i=0;i<src.size();++i)src[i]=(unsigned char)(i%200+1);
    FX_RECT one{1,1,3,2};
    /* Not committed: accepted, dropped. */
    CHECK(fx_firmware_present(&d,src.data(),128,pitch,nullptr,0,&one,1,copyRow) && !rows);
    fx_firmware_commit(&d,1);
    for(int y=0;y<4;++y){
        for(int x=0;x<32;++x)CHECK(fb[y*40+x]==0);
        for(int x=32;x<40;++x)CHECK(fb[y*40+x]==0xee);
    }
    /* First present after commit is complete, whatever is dirty. */
    CHECK(fx_firmware_present(&d,src.data(),128,pitch,nullptr,0,&one,1,copyRow));
    for(int y=0;y<4;++y){
        CHECK(!std::memcmp(fb+y*40,src.data()+y*32,32));
        for(int x=32;x<40;++x)CHECK(fb[y*40+x]==0xee);
    }
    /* Incremental: only the dirty and move destination rectangles change. */
    std::vector<unsigned char> next(src.size(),0x55);
    FX_MOVE move{0,0,{6,3,8,4}};
    rows=0;
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,&move,1,&one,1,copyRow) && rows==2);
    for(int y=0;y<4;++y)for(int x=0;x<8;++x){
        bool hit=(y==1&&x>=1&&x<3)||(y==3&&x>=6);
        CHECK(fb[y*40+4*x]==(hit?0x55:src[y*32+4*x]));
    }
    /* Out-of-range and inverted rectangles are clipped, never overrun. */
    FX_RECT bad[]={{-9,-9,0,0},{5,3,2,1},{8,4,99,99},{0x7fffffff,0,-1,4}};
    rows=0;
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,nullptr,0,bad,4,copyRow) && !rows);
    FX_RECT huge{-0x7fffffff,-0x7fffffff,0x7fffffff,0x7fffffff};
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,nullptr,0,&huge,1,copyRow) && rows==4);
    /* Malformed requests. */
    CHECK(!fx_firmware_present(&d,next.data(),127,pitch,nullptr,0,&one,1,copyRow));
    CHECK(!fx_firmware_present(&d,next.data(),128,28,nullptr,0,&one,1,copyRow));
    CHECK(!fx_firmware_present(&d,next.data(),128,33,nullptr,0,&one,1,copyRow));
    CHECK(!fx_firmware_present(&d,nullptr,128,pitch,nullptr,0,&one,1,copyRow));
    CHECK(!fx_firmware_present(&d,next.data(),128,pitch,nullptr,1,nullptr,0,copyRow));
    /* No trailing padding is required from a wide-pitch source. */
    CHECK(fx_firmware_source_bytes(d.frame.post.layout,64)==64*3+32);

    /* Hidden source goes black and stays so; showing it forces a full copy. */
    fx_firmware_visible(&d,0);
    CHECK(fb[0]==0);rows=0;
    CHECK(fx_firmware_present(&d,src.data(),128,pitch,nullptr,0,&one,1,copyRow) && !rows);
    fx_firmware_visible(&d,1);
    CHECK(fx_firmware_present(&d,src.data(),128,pitch,nullptr,0,&one,1,copyRow) && rows==4);
    /* Sleep: no writes of any kind, and dark after resume until visible. */
    fx_firmware_power(&d,0);
    unsigned char saved[sizeof(fb)];std::memcpy(saved,fb,sizeof(fb));rows=0;
    fx_firmware_black(&d);fx_firmware_visible(&d,1);fx_firmware_commit(&d,1);
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,nullptr,0,&one,1,copyRow) && !rows);
    CHECK(!std::memcmp(saved,fb,sizeof(fb)));
    fx_firmware_power(&d,1);
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,nullptr,0,&one,1,copyRow) && !rows);
    fx_firmware_visible(&d,1);
    CHECK(fx_firmware_present(&d,next.data(),128,pitch,nullptr,0,&one,1,copyRow) && rows==4);

    /* Crash writes clip and tolerate a hostile size. */
    std::memset(fb,0xee,sizeof(fb));
    std::vector<unsigned char> crash(16*16,0x11);
    fx_firmware_crash_write(&d.frame,crash.data(),4,4,16,6,3);
    for(std::size_t i=0;i<sizeof(fb);++i)CHECK(fb[i]==((i>=3*40+24&&i<3*40+32)?0x11:0xee));
    fx_firmware_crash_write(&d.frame,crash.data(),4,4,16,8,0);
    fx_firmware_crash_write(&d.frame,crash.data(),0x40000001u,1,16,0,0);
    fx_firmware_crash_write(&d.frame,crash.data(),4,1,8,0,0);
    CHECK(fb[0]==0xee);
    d.frame.owned=0;fx_firmware_crash_write(&d.frame,crash.data(),4,4,16,0,0);
    CHECK(fb[0]==0xee);
    return 0;
}
