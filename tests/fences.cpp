#include "gtx570/fences.h"
#include "check.h"
int main()
{
    FX_FENCES q{};unsigned long long a,b;
    CHECK(fx_fence_issue(&q,&a) && a==1);
    CHECK(fx_fence_issue(&q,&b) && b==2);
    CHECK(!fx_fence_done(&q,a) && !fx_fence_complete(&q,3));
    CHECK(fx_fence_complete(&q,a) && fx_fence_done(&q,a) && !fx_fence_done(&q,b));
    CHECK(!fx_fence_complete(&q,0));
    q.quarantined=1; CHECK(!fx_fence_issue(&q,&a) && !fx_fence_complete(&q,b));
    CHECK(!fx_fence_done(&q,b));
    q={}; q.issued=~0ull; CHECK(!fx_fence_issue(&q,&a));
    return 0;
}
