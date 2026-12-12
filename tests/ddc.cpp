#include "gtx570/ddc.h"
#include "fixtures.h"
#include "check.h"
static Sample data=extended();
static int level=1, calls, shortRead, unplug;
static int samplePin(void *, unsigned pin) { return pin==9 ? level : -1; }
static int transfer(void *, unsigned bus, FX_I2C_MSG *m, unsigned count,
                    unsigned speed, unsigned timeout)
{
    unsigned block=(unsigned)calls++;
    if (bus!=2 || speed!=60 || timeout!=50 || count!=(block<2?2u:3u)) return -1;
    if (count==3) {
        if (m->address!=0x30 || m->read || m->length!=1 || *m->data!=1) return -1;
        ++m;
    }
    if (m->address!=0x50 || m->read || m->length!=1 || *m->data!=(block%2)*128 ||
        m[1].address!=0x50 || !m[1].read || m[1].length!=128 || block>=4) return -1;
    memcpy(m[1].data,data.data()+128*block,128);
    if (unplug) level=0;
    return shortRead?127:128;
}
int main()
{
    FX_TOPOLOGY top{};
    FX_EDID scratch{};
    FX_DDC io{nullptr,samplePin,transfer};
    top.count=1;
    auto &t=top.targets[0];
    auto &m=top.monitors[0];
    t.gpio=9; t.bus=2; t.speed=7; t.access=5; t.connector=FxHdmi;
    t.activeHigh=t.hpdValid=t.hpdMask=1;
    auto poll=[&]{calls=0;return fx_poll_monitor(&top,0,&io,&scratch);};
    CHECK(poll()==FxConnected && calls==2 && m.bytes==256);
    data[126]=3; checksum(data.data());
    for (int i:{256,384}) std::copy_n(data.data()+128,128,data.data()+i);
    CHECK(poll()==FxConnected && calls==4 && m.bytes==512);
    shortRead=1; CHECK(poll()==FxConnected && !m.bytes && calls==1);
    shortRead=0; data[511]^=1; CHECK(poll()==FxConnected && !m.bytes);
    data[126]=255; checksum(data.data()); CHECK(poll()==FxConnected && calls==1 && !m.bytes);
    data=sample(); unplug=1; CHECK(poll()==FxUnobserved && !m.bytes);
    unplug=0; CHECK(poll()==FxDisconnected && !calls);
    t.activeHigh=0; CHECK(poll()==FxConnected && m.bytes==128);
    level=-1; CHECK(poll()==FxUnobserved && !calls && !m.bytes);
    t.hpdValid=t.hpdMask=0; CHECK(poll()==FxConnected && m.bytes==128);
    t.hybrid=1; CHECK(poll()==FxUnobserved && !calls);
    t.hybrid=0; t.access=6; CHECK(poll()==FxUnobserved && !calls);
    return 0;
}
