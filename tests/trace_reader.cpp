#include "gtx570/trace_reader.hpp"
#include "check.h"
int main()
{
    using namespace ferrox;
    TraceLine t{};
    CHECK(parse_trace("kd: FerroxTrace v=1 id=2 seq=3 event=3 status=00000000 phase=1 reset=0 x=4225 y=200000000\r",t));
    CHECK(t.id==2 && t.seq==3 && t.event==3 && t.x==4225 && t.y==200000000);
    CHECK(parse_trace("FerroxTrace v=1 id=2 seq=4 event=5 status=c00000bb phase=2 reset=1 x=0 y=0",t));
    CHECK(t.status==0xc00000bbu && t.reset==1);
    CHECK(!parse_trace("FerroxTrace v=2 id=2 seq=4 event=5 status=c00000bb phase=2 reset=1 x=0 y=0",t));
    CHECK(!parse_trace("FerroxTrace v=1 id=2 seq=4 event=5 status=c00000bb phase=2 reset=1 x=0 y=0 more",t));
    CHECK(!parse_trace("FerroxTrace v=1 id=4294967296 seq=4 event=5 status=c00000bb phase=2 reset=1 x=0 y=0",t));
    CHECK(!parse_trace("FerroxTrace v=1 id=2 seq=0 event=5 status=c00000bb phase=2 reset=1 x=0 y=0",t));
    CHECK(!parse_trace("FerroxTrace v=1 id=2 seq=4 event=5 status=c00000bb phase=2 reset=3 x=0 y=0",t));
    CHECK(parse_trace("FerroxTrace v=1 id=2 seq=4 event=14 status=00000000 phase=1 reset=0 x=2 y=16",t));
    CHECK(t.event==14 && t.x==2 && t.y==16);
    CHECK(trace_order(0,1)==TraceOrder::first);
    CHECK(trace_order(0,2)==TraceOrder::gap);
    CHECK(trace_order(1,2)==TraceOrder::contiguous);
    CHECK(trace_order(2,4)==TraceOrder::gap);
    CHECK(trace_order(4,4)==TraceOrder::stale);
    return 0;
}
