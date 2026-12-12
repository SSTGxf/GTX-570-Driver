#pragma once
#include "telemetry.h"
/* Backend returns a fresh snapshot through a typed interface; no arbitrary
 * register reads. Hardware callbacks must be independently verified, powered
 * and serialized. Absent backend and stale readings remain unavailable. */
typedef int (*FX_SAMPLE)(void *,FX_METRICS *);
typedef struct {
    void *context; FX_SAMPLE sample;
} FX_SENSOR_BACKEND;
typedef struct {
    FX_METRICS metrics;
    unsigned long long tick;
    int fresh;
} FX_SENSOR_CACHE;
static __inline unsigned fx_metrics_validate(FX_METRICS *m)
{
    unsigned mask=m->valid&255u;
    if(m->tempMilliC<-40000 || m->tempMilliC>150000) mask&=~(unsigned)FxMetricTemp;
    if(!m->coreKHz || m->coreKHz>10000000u) mask&=~(unsigned)FxMetricCoreClock;
    if(!m->memoryKHz || m->memoryKHz>20000000u) mask&=~(unsigned)FxMetricMemoryClock;
    if(m->fanRpm>30000u) mask&=~(unsigned)FxMetricFan;
    if(m->busyPermille>1000u) mask&=~(unsigned)FxMetricGpuBusy;
    if(m->powerMilliW>2000000u) mask&=~(unsigned)FxMetricPower;
    if(!m->vramTotal) mask&=~(unsigned)FxMetricVramTotal;
    if(!(mask&FxMetricVramTotal) || m->vramUsed>m->vramTotal) mask&=~(unsigned)FxMetricVramUsed;
    m->valid=mask;return mask;
}
static __inline int fx_sensor_poll(FX_SENSOR_CACHE *c,const FX_SENSOR_BACKEND *b,
    unsigned long long now,int powered,int quarantined)
{
    FX_SENSOR_CACHE empty={0};
    if(!c) return 0;
    if(c->fresh && now<c->tick) {*c=empty;return 0;}
    *c=empty;
    if(!powered || quarantined || !b || !b->sample || !b->sample(b->context,&c->metrics)) {
        *c=empty;return 0;
    }
    if(!fx_metrics_validate(&c->metrics)) {*c=empty;return 0;}
    c->tick=now;c->fresh=1;return 1;
}
static __inline int fx_sensor_snapshot(const FX_SENSOR_CACHE *c,unsigned long long now,
    unsigned long long maxAge,FX_METRICS *out)
{
    FX_METRICS empty={0};
    if(!out) return 0;
    *out=empty;
    if(!c || !c->fresh || now<c->tick || now-c->tick>maxAge) return 0;
    *out=c->metrics;return 1;
}
