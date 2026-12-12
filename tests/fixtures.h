#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

using Sample = std::array<unsigned char,512>;
inline void checksum(unsigned char *p, unsigned n=128)
{
    unsigned sum = 0;
    for (unsigned i=0; i<n-1; ++i) sum += p[i];
    p[n-1] = static_cast<unsigned char>(0u-sum);
}

// Synthetic 1920x1080 progressive, 148.5 MHz, totals 2200 x 1125.
inline Sample sample()
{
    Sample b{};
    std::fill_n(b.begin()+1,6,255);
    b[8]=0x04; b[9]=0x43; // ABC
    b[10]=0x34; b[11]=0x12;
    b[18]=1; b[19]=4; b[20]=0xa0;
    b[21]=52; b[22]=29; b[24]=6;
    b[35]=0x20; b[36]=0x10;
    std::fill_n(b.begin()+38,16,1);
    b[38]=129; b[39]=0x80; // 1280x1024 @ 60
    const unsigned char dtd[18] = {0x02,0x3a,0x80,0x18,0x71,0x38,45,0x40,
        88,44,0x45,0,0x08,0x22,0x21,0,0,0x1e};
    std::copy_n(dtd,18,b.begin()+54);
    for (int i=72; i<126; i+=18) b[i+3]=0x10;
    checksum(b.data());
    return b;
}

inline Sample extended()
{
    auto b = sample();
    b[126]=1;
    checksum(b.data());
    auto p=b.data()+128;
    p[0]=2; p[1]=3; p[2]=8; p[3]=1; p[4]=0x43;
    p[5]=0x84; p[6]=16; p[7]=127;
    std::copy_n(b.begin()+54,18,p+8);
    checksum(p);
    return b;
}
