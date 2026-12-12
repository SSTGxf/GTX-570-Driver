#include "gtx570/telemetry.h"
#include "check.h"
int main()
{
    FX_METRICS m{}; unsigned long long left=123;
    CHECK(fx_thermal_health(&m,85000,95000)==FxHealthUnknown);
    CHECK(!fx_vram_headroom(&m,&left) && left==0);
    m.valid=FxMetricTemp; m.tempMilliC=0;
    CHECK(fx_thermal_health(&m,85000,95000)==FxHealthNormal);
    m.tempMilliC=85000; CHECK(fx_thermal_health(&m,85000,95000)==FxHealthWarning);
    m.tempMilliC=95000; CHECK(fx_thermal_health(&m,85000,95000)==FxHealthCritical);
    m.tempMilliC=151000; CHECK(fx_thermal_health(&m,85000,95000)==FxHealthUnknown);
    CHECK(fx_thermal_health(&m,95000,85000)==FxHealthUnknown);
    m.valid=FxMetricVramTotal|FxMetricVramUsed; m.vramTotal=1280ull*1024*1024;
    m.vramUsed=1024ull*1024*1024;
    CHECK(fx_vram_headroom(&m,&left) && left==256ull*1024*1024);
    m.vramUsed=m.vramTotal+1; CHECK(!fx_vram_headroom(&m,&left));
    FX_TRACE t{}; fx_trace_record(&t,FxTraceStart,0);
    fx_trace_record(&t,FxTraceStartResult,0xc00000bb);
    CHECK(t.count==2 && t.lastEvent==FxTraceStartResult && t.lastStatus==0xc00000bb);
    t.count=~0ull; fx_trace_record(&t,FxTraceStop,0); CHECK(t.count==~0ull);
    return 0;
}
