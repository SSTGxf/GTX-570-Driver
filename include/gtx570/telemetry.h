#pragma once
/* Ferrox telemetry v1. Measurements and validity are independent:
 * zero usage, zero degrees, and an unavailable reading are not equivalent.
 * No hardware addresses or kernel pointers in this interface. */
enum {
    FxMetricTemp=1u, FxMetricCoreClock=2u, FxMetricMemoryClock=4u,
    FxMetricFan=8u, FxMetricVramTotal=16u, FxMetricVramUsed=32u,
    FxMetricGpuBusy=64u, FxMetricPower=128u
};
typedef struct {
    unsigned valid;
    int tempMilliC;
    unsigned coreKHz, memoryKHz, fanRpm, busyPermille, powerMilliW;
    unsigned long long vramTotal, vramUsed;
} FX_METRICS;
typedef enum { FxHealthUnknown, FxHealthNormal, FxHealthWarning, FxHealthCritical } FX_HEALTH;

/* User-selected lab warning policy, NOT a replacement for the board's
 * hardware thermal protection. Missing/invalid readings stay unknown. */
static __inline FX_HEALTH fx_thermal_health(const FX_METRICS *m, int warn, int critical)
{
    if (!m || !(m->valid & FxMetricTemp) || warn >= critical ||
        m->tempMilliC < -40000 || m->tempMilliC > 150000) return FxHealthUnknown;
    if (m->tempMilliC >= critical) return FxHealthCritical;
    if (m->tempMilliC >= warn) return FxHealthWarning;
    return FxHealthNormal;
}

/* VRAM in-use is the driver's residency accounting, not BAR aperture size. */
static __inline int fx_vram_headroom(const FX_METRICS *m, unsigned long long *out)
{
    if (!out) return 0;
    *out=0;
    if (!m || (m->valid & (FxMetricVramTotal|FxMetricVramUsed)) !=
        (FxMetricVramTotal|FxMetricVramUsed) || !m->vramTotal ||
        m->vramUsed>m->vramTotal) return 0;
    *out=m->vramTotal-m->vramUsed;
    return 1;
}

typedef enum {
    FxTraceAdd=1, FxTraceStart, FxTraceIdentify, FxTracePost, FxTraceStartResult,
    FxTraceStop, FxTracePower, FxTraceRemove, FxTracePresentRejected,
    FxTraceVram, FxTraceTemperature, FxTraceTach, FxTraceHpd, FxTracePcie, FxTracePcieMax, FxTraceBoard, FxTraceEngines, FxTraceRom,
    FxTraceClock, FxTraceMemoryLayout, FxTraceIdentifyStep
} FX_TRACE_EVENT;
typedef struct {
    unsigned long long count;
    unsigned lastStatus, lastEvent;
} FX_TRACE;
static __inline void fx_trace_record(FX_TRACE *t, FX_TRACE_EVENT event, unsigned status)
{
    if (t->count != ~0ull) ++t->count;
    t->lastStatus=status;
    t->lastEvent=(unsigned)event;
}
