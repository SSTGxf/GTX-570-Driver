#include <cstring>
#include "gtx570/topology.h"
#include "check.h"
static void checksum(unsigned char *r) {
    unsigned sum=0;r[511]=0;for(unsigned i=0;i<511;++i)sum+=r[i];r[511]=static_cast<unsigned char>(0u-sum);
}
int main() {
    unsigned char r[512]={};
    r[0]=0x55;r[1]=0xaa;r[2]=1;r[0x18]=0x40;
    memcpy(r+0x40,"PCIR",4);
    r[0x44]=0xde;r[0x45]=0x10;r[0x46]=0x81;r[0x47]=0x10;
    r[0x4a]=24;r[0x4f]=3;r[0x50]=1;
    checksum(r);
    CHECK(fx_rom_identity(r,512,0x1081,nullptr,nullptr));
    FX_TOPOLOGY t{};CHECK(!fx_discover(&t,r,512,0x1081));
    CHECK(!fx_rom_identity(r,512,0x1086,nullptr,nullptr));
    CHECK(!fx_rom_identity(r,511,0x1081,nullptr,nullptr));
    r[100]^=1;CHECK(!fx_rom_identity(r,512,0x1081,nullptr,nullptr));
    const unsigned char sample[]="123456789";
    CHECK(fx_rom_crc32(sample,9)==0xcbf43926u);
    return 0;
}
