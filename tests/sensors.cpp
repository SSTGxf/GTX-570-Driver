#include "gtx570/sensors.h"
#include "check.h"
static int sample(void *ctx,FX_METRICS *out)
{
    *out=*static_cast<FX_METRICS *>(ctx);return 1;
}
int main()
{
    FX_SENSOR_CACHE c{};FX_METRICS m{},out{};
    CHECK(!fx_sensor_poll(&c,nullptr,1,1,0));
    m.valid=FxMetricTemp|FxMetricFan|FxMetricVramTotal|FxMetricVramUsed|FxMetricGpuBusy;
    m.tempMilliC=70000;m.fanRpm=0;m.vramTotal=1280ull<<20;m.vramUsed=m.vramTotal+1;m.busyPermille=1001;
    FX_SENSOR_BACKEND b{&m,sample};
    CHECK(!fx_sensor_poll(&c,&b,1,0,0));
    CHECK(fx_sensor_poll(&c,&b,2,1,0));
    CHECK(fx_sensor_snapshot(&c,3,1,&out));
    CHECK(out.valid==(FxMetricTemp|FxMetricFan|FxMetricVramTotal));
    CHECK(!fx_sensor_snapshot(&c,4,1,&out) && !out.valid);
    CHECK(!fx_sensor_poll(&c,&b,5,1,1));
    CHECK(!fx_sensor_snapshot(&c,5,1,&out));
    return 0;
}
