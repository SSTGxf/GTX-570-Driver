#include "gtx570/recovery.h"
#include "check.h"
#include <climits>
int main()
{
    CHECK(fx_recovery_allows_access(0));
    CHECK(!fx_recovery_allows_access(1));
    CHECK(!fx_recovery_allows_access(-1));
    CHECK(!fx_recovery_allows_access(LONG_MAX));
    return 0;
}
