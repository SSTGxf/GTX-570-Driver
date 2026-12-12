#include "gtx570/queue.h"
#include "check.h"
int main()
{
    unsigned words[8]={},values[]={1,2};FX_PUSH p{words,8,0};
    FX_QUEUE q{};unsigned long long a=0,b=0;
    FX_METHOD_RULE rules[]={{0,0x100,~0u,1},{0,0x104,~0u,2}};
    CHECK(fx_push_methods(&p,FxInc,0,0x100,values,2));
    CHECK(!fx_queue_submit(&q,words,p.used,rules,1,1,10,&a));
    CHECK(fx_queue_submit(&q,words,p.used,rules,2,1,10,&a));
    CHECK(a==1 && q.count==1);
    words[1]=9;CHECK(q.jobs[0].words[1]==1);
    CHECK(!fx_queue_submit(&q,words,p.used,rules,2,2,10,&b));
    words[1]=1;CHECK(fx_queue_submit(&q,words,p.used,rules,2,2,2,&b));
    CHECK(!fx_queue_complete(&q,b));
    CHECK(fx_queue_complete(&q,a));
    CHECK(fx_queue_poll(&q,3));
    CHECK(!fx_queue_poll(&q,4) && q.fences.quarantined && q.count==1);
    CHECK(!fx_queue_complete(&q,b));
    CHECK(!fx_queue_submit(&q,words,p.used,rules,2,5,10,&a));
    FX_QUEUE fresh{};CHECK(!fx_queue_submit(&fresh,words,p.used,rules,2,~0ull,1,&a));
    for(unsigned i=0;i<FX_QUEUE_DEPTH;++i)
        CHECK(fx_queue_submit(&fresh,words,p.used,rules,2,i,100,&a));
    CHECK(!fx_queue_submit(&fresh,words,p.used,rules,2,20,100,&a));
    return 0;
}
