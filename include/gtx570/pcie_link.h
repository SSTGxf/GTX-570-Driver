#pragma once
/* Read-only conventional PCI config-space decoder. No device access.
 * PCIe capability ID 0x10, Link Capabilities +0x0c, Link Status +0x12.
 * GF110 is a Gen1/Gen2 endpoint. Reject unknown encodings and training.
 * Reference: PCI Express capability register layout / Linux pci_regs.h. */
typedef struct { unsigned generation,width,maxGeneration,maxWidth; } FX_PCIE_LINK;
static __inline int fx_pcie_width(unsigned n) {
    return n==1u || n==2u || n==4u || n==8u || n==12u || n==16u || n==32u;
}
static __inline int fx_pcie_link(const unsigned char *c,unsigned size,unsigned next,FX_PCIE_LINK *out) {
    unsigned long long visited=0;
    unsigned found=0,cap=0,sta=0,flags=0,i;
    FX_PCIE_LINK result={0,0,0,0};
    if(!out)return 0;
    *out=result;
    if(!c || size!=256 || !(c[6]&0x10u))return 0;
    while(next) {
        unsigned long long bit;
        if(next<64 || next>252 || (next&3u))return 0;
        bit=1ull<<(next/4);
        if(visited&bit)return 0;
        visited|=bit;
        if(c[next]==0x10u) {
            if(found || next>236u)return 0;
            found=next;
            flags=(unsigned)c[next+2]|((unsigned)c[next+3]<<8);
            cap=(unsigned)c[next+12]|((unsigned)c[next+13]<<8);
            sta=(unsigned)c[next+18]|((unsigned)c[next+19]<<8);
        }
        next=c[next+1];
    }
    if(!found || !(flags&15u) || (flags&15u)>2u || ((flags>>4)&15u)>1u || (sta&0x0800u))return 0;
    for(i=1;i<=4;++i)if(visited&(1ull<<(found/4+i)))return 0;
    result.generation=sta&15u;result.width=(sta>>4)&63u;
    result.maxGeneration=cap&15u;result.maxWidth=(cap>>4)&63u;
    if(!result.generation || result.generation>result.maxGeneration || result.maxGeneration>2u ||
       !fx_pcie_width(result.width) || !fx_pcie_width(result.maxWidth) ||
       result.width>result.maxWidth || result.maxWidth>16u)return 0;
    *out=result;return 1;
}
