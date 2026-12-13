#include "gtx570/ddc_wire.h"
#include "check.h"
#include <vector>
#include <cstring>
struct Bus {
    std::vector<int> senses;
    unsigned pos{},writes{};
    unsigned long long now{};
    unsigned scl{1},sda{1};
    bool frozen{},stretch{};
};
static int drive(void *p,unsigned c,unsigned d)
{
    auto &b=*static_cast<Bus*>(p);b.scl=c;b.sda=d;++b.writes;return 1;
}
static int sense(void *p)
{
    auto &b=*static_cast<Bus*>(p);
    if(b.stretch && b.pos>=1)return 0;
    return b.pos<b.senses.size()?b.senses[b.pos++]:-1;
}
static unsigned long long now(void *p){return static_cast<Bus*>(p)->now;}
static void pause(void *p,unsigned u){auto &b=*static_cast<Bus*>(p);if(!b.frozen)b.now+=u;}
static void send(Bus &b,unsigned v)
{
    for(unsigned i=0;i<8;++i)b.senses.push_back(1|int(((v>>(7-i))&1)*2));
    b.senses.push_back(1);
}
static void start(Bus &b){b.senses.push_back(3);}
static Bus response(const unsigned char *data,bool segment)
{
    Bus b;b.senses.push_back(3);
    if(segment){start(b);send(b,0x60);send(b,1);}
    start(b);send(b,0xa0);send(b,0);
    start(b);send(b,0xa1);
    for(unsigned i=0;i<128;++i) {
        for(unsigned k=0;k<8;++k)b.senses.push_back(1|int(((data[i]>>(7-k))&1)*2));
        b.senses.push_back(i==127?3:1);
    }
    b.senses.push_back(1);b.senses.push_back(3);
    return b;
}
int main()
{
    unsigned char data[128],out[128],offset=0,seg=1;
    for(unsigned i=0;i<128;++i)data[i]=(unsigned char)i;
    std::memset(out,0x55,sizeof(out));
    FX_I2C_MSG msgs[]={{0x30,1,&seg,0},{0x50,1,&offset,0},{0x50,128,out,1}};
    Bus b=response(data,false);FX_DDC_WIRE io{&b,drive,sense,now,pause};
    CHECK(fx_ddc_wire_transfer(&io,msgs+1,2,100,50)==128);
    CHECK(!std::memcmp(data,out,128) && b.pos==b.senses.size() && b.scl && b.sda);
    b=response(data,true);
    CHECK(fx_ddc_wire_transfer(&io,msgs,3,60,50)==128);
    b=response(data,false);offset=5;
    CHECK(fx_ddc_wire_transfer(&io,msgs+1,2,100,50)==-1 && !b.writes);
    offset=0;b=response(data,false);b.senses[10]=3; // address ACK becomes NACK
    std::memset(out,0x55,sizeof(out));
    CHECK(fx_ddc_wire_transfer(&io,msgs+1,2,100,50)==-1 && out[0]==0x55 && b.scl && b.sda);
    b=response(data,false);b.stretch=true;
    CHECK(fx_ddc_wire_transfer(&io,msgs+1,2,100,50)==-1 && b.writes<10);
    b=response(data,false);
    CHECK(fx_ddc_wire_transfer(&io,msgs+1,2,100,1)==-1 && out[0]==0x55);
    return 0;
}
