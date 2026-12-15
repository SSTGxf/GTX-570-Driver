#include "gtx570/pcie_link.h"
#include "check.h"
int main() {
    unsigned char c[256]={};
    c[6]=0x10;c[64]=1;c[65]=80;c[80]=0x10;c[82]=2;
    c[92]=2;c[93]=1; // max Gen2 x16
    c[98]=0x82; // negotiated Gen2 x8
    FX_PCIE_LINK l{};
    CHECK(fx_pcie_link(c,256,64,&l));
    CHECK(l.generation==2 && l.width==8 && l.maxGeneration==2 && l.maxWidth==16);
    c[99]=8;CHECK(!fx_pcie_link(c,256,64,&l));CHECK(!l.width);c[99]=0;
    c[98]=0x83;CHECK(!fx_pcie_link(c,256,64,&l));c[98]=0x82;
    c[98]=0x32;CHECK(!fx_pcie_link(c,256,64,&l));c[98]=0x82;
    c[81]=64;CHECK(!fx_pcie_link(c,256,64,&l));c[81]=0;
    c[81]=84;CHECK(!fx_pcie_link(c,256,64,&l));c[81]=0;
    c[81]=112;c[112]=0x10;CHECK(!fx_pcie_link(c,256,64,&l));c[81]=0;
    CHECK(!fx_pcie_link(c,255,64,&l));
    CHECK(!fx_pcie_link(c,256,252,&l));
    c[6]=0;CHECK(!fx_pcie_link(c,256,64,&l));
    return 0;
}
