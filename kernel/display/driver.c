#define DXGKDDI_INTERFACE_VERSION 0x300E /* WDDM 1.2 structure layouts */
#include <ntddk.h>
#include <dispmprt.h>
#include "hal.h"
#include "native.h"
#include "../../include/gtx570/clocks_gf110.h"
#pragma warning(disable:4505) /* MapPostWritable is for the display build only. */
#include "post.h"
#include "../../include/gtx570/init_gf110.h"
#include "../../include/gtx570/ddc.h"
C_ASSERT(DXGKDDI_INTERFACE_VERSION == DXGKDDI_INTERFACE_VERSION_WIN8);
#include "../../include/gtx570/lifecycle.h"
#include "../../include/gtx570/recovery.h"
#include "../../include/gtx570/telemetry.h"
#include "../../include/gtx570/display_gate.h"
#include "../../include/gtx570/sensors.h"

typedef struct {
    PDEVICE_OBJECT pdo; // Borrowed until Remove.
    EX_RUNDOWN_REF lifetime;
    KMUTEX mutex;
    FX_PHASE phase;
    volatile LONG resetRequested;
    ULONG traceId;
    FX_TRACE trace;
    FX_SENSOR_CACHE sensors; /* No persistent live sampling backend. */
    POST_DISPLAY display;
    FX_TOPOLOGY topology;
    FX_DDC ddc; // No hardware callbacks until board validation.
    FX_EDID scratch;
} ADAPTER;

static volatile LONG NextTraceId;

/* Passive-level only, serialized by the adapter mutex or exclusive lifetime.
 * Fixed schema for debugger capture, no pointers, no extra MMIO. */
static VOID FerroxRecordTrace(ADAPTER *a, FX_TRACE_EVENT event, NTSTATUS status, ULONG x, ULONG y)
{
    fx_trace_record(&a->trace,event,(unsigned)status);
    DbgPrintEx(DPFLTR_IHVVIDEO_ID,DPFLTR_INFO_LEVEL,
        "FerroxTrace v=1 id=%u seq=%I64u event=%u status=%08x phase=%u reset=%u x=%u y=%u\n",
        a->traceId,a->trace.count,(UINT)event,(UINT)status,(UINT)a->phase,
        (UINT)InterlockedCompareExchange(&a->resetRequested,0,0),x,y);
}

// Dxgkrnl owns callback admission until Remove. Drain admitted operations
// before freeing the nonpaged context. No queued work or callback retention.
static BOOLEAN Enter(ADAPTER *a)
{
    if (!a || KeGetCurrentIrql() != PASSIVE_LEVEL || !ExAcquireRundownProtection(&a->lifetime))
        return FALSE;
    KeWaitForSingleObject(&a->mutex, Executive, KernelMode, FALSE, NULL);
    return TRUE;
}

static VOID Leave(ADAPTER *a)
{
    KeReleaseMutex(&a->mutex, FALSE);
    ExReleaseRundownProtection(&a->lifetime);
}

#include "monitor.h"
#include "../../include/gtx570/vidpn.h"
#include "../../include/gtx570/present.h"

/* The empty VidPN is always supported. Until a live route is validated
 * no nonempty VidPN may be accepted, including a firmware-looking ID. */
static NTSTATUS IsSupportedVidPn(HANDLE context, DXGKARG_ISSUPPORTEDVIDPN *args)
{
    UNREFERENCED_PARAMETER(context);
    if (!args) return STATUS_INVALID_PARAMETER;
    args->IsVidPnSupported = (BOOLEAN)(args->hDesiredVidPn == 0 &&
        fx_path_supported(NULL, NULL, 0));
    return STATUS_SUCCESS;
}

/* Validate the DDI envelope without dereferencing OS source or lists.
 * No operational shadow, MDL or writable scanout exists yet. */
static NTSTATUS PresentDisplayOnly(HANDLE context, const DXGKARG_PRESENT_DISPLAYONLY *args)
{
    ADAPTER *a = context;
    if (!args || args->VidPnSourceId != 0 || !args->pSource ||
        args->BytesPerPixel != 4 || args->Pitch <= 0 ||
        ((ULONG)args->Pitch & 3u) ||
        args->NumMoves > FX_PRESENT_RECT_LIMIT || args->NumDirtyRects > FX_PRESENT_RECT_LIMIT ||
        (args->NumMoves && !args->pMoves) || (args->NumDirtyRects && !args->pDirtyRect))
        return STATUS_INVALID_PARAMETER;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    FerroxRecordTrace(a,FxTracePresentRejected,STATUS_DEVICE_NOT_READY,args->NumMoves,args->NumDirtyRects);
    Leave(a);
    return STATUS_DEVICE_NOT_READY;
}

static VOID InvalidateDisplay(ADAPTER *a)
{
    DropPost(&a->display);
    RtlZeroMemory(&a->topology, sizeof(a->topology));
    RtlZeroMemory(&a->ddc, sizeof(a->ddc));
    RtlZeroMemory(&a->scratch, sizeof(a->scratch));
    RtlZeroMemory(&a->sensors, sizeof(a->sensors));
}

static NTSTATUS Add(PDEVICE_OBJECT pdo, PVOID *context)
{
    ADAPTER *a;
    if (!context) return STATUS_INVALID_PARAMETER;
    *context = NULL;
    if (!pdo || KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    a = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*a), 'xreF');
    if (!a) return STATUS_INSUFFICIENT_RESOURCES;
    a->pdo = pdo;
    ExInitializeRundownProtection(&a->lifetime);
    KeInitializeMutex(&a->mutex, 0);
    a->phase = FxAdded;
    a->traceId = (ULONG)InterlockedIncrement(&NextTraceId);
    FerroxRecordTrace(a,FxTraceAdd,STATUS_SUCCESS,0,0);
    *context = a;
    return STATUS_SUCCESS;
}

static NTSTATUS Start(PVOID context, DXGK_START_INFO *start,
    DXGKRNL_INTERFACE *dx, ULONG *views, ULONG *children)
{
    ADAPTER *a = context;
    FX_RESOURCES resources;
    FX_HW_PROBE probe;
    FX_INIT init = {0};
    FX_NATIVE_IO nativeIo;
    FX_VRAM_LAYOUT memory = {0};
    unsigned engineMask = 0, gpcKHz = 0, memoryKHz = 0;
    unsigned verified = 0, x = 0, y = 0;
    int sampled;
    NTSTATUS status = STATUS_INVALID_DEVICE_STATE;
    UNREFERENCED_PARAMETER(start);
    if (views) *views = 0;
    if (children) *children = 0;
    if (!context || !views || !children) return STATUS_INVALID_PARAMETER;
    if (!dx || dx->Size < RTL_SIZEOF_THROUGH_FIELD(DXGKRNL_INTERFACE, DxgkCbReadDeviceSpace) ||
        !dx->DxgkCbReadDeviceSpace || !dx->DxgkCbGetDeviceInformation || !Enter(a))
        return STATUS_INVALID_DEVICE_STATE;
    if (!fx_recovery_allows_access(InterlockedCompareExchange(&a->resetRequested, 0, 0))) {
        Leave(a);
        return STATUS_DEVICE_NOT_READY;
    }
    if (fx_transition(&a->phase, FxBegin)) {
        RtlZeroMemory(&resources,sizeof(resources));
        FerroxRecordTrace(a,FxTraceStart,STATUS_SUCCESS,0,0);
        status = IdentifyAdapter(dx, a->pdo, &resources, &a->resetRequested);
        FerroxRecordTrace(a,FxTraceIdentify,status,resources.device,resources.boot0);
        FerroxRecordTrace(a,FxTraceIdentifyStep,status,resources.identifyStep,0);
        if (fx_init_identity(&init, NT_SUCCESS(status))) {
            verified |= FxGateIdentity;
            FerroxRecordTrace(a,FxTraceBoard,STATUS_SUCCESS,
                (resources.subsystemDevice<<16)|resources.subsystemVendor,resources.revision);
            FerroxRecordTrace(a,FxTracePcie,resources.linkValid?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                resources.link.generation,resources.link.width);
            FerroxRecordTrace(a,FxTracePcieMax,resources.linkValid?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                resources.link.maxGeneration,resources.link.maxWidth);
            probe.pdo=a->pdo;probe.dx=dx;probe.resources=&resources;probe.reset=&a->resetRequested;
            nativeIo.context=&probe;nativeIo.read=ReadNativeRegister;
            sampled=fx_native_engines(&nativeIo,&x,&y);
            FerroxRecordTrace(a,FxTraceEngines,sampled?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                sampled?x:0,sampled?y:0);
            if(sampled) engineMask=y;
            sampled=fx_vram_stable(&nativeIo,&memory);
            x=memory.total;
            y=memory.active;
            FerroxRecordTrace(a,FxTraceVram,sampled?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                sampled?x:0,sampled?y:0);
            FerroxRecordTrace(a,FxTraceMemoryLayout,sampled?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                sampled?memory.disabled&((1u<<memory.slots)-1u):0,
                sampled?memory.slots|(fx_vram_stock(&memory)?256u:0u):0);
            (void)fx_init_memory(&init,fx_vram_stock(&memory),x,y);
            /* Clock evidence is optional. No PLL programming or engine activation. */
            if(engineMask&0x1000u) gpcKHz=fx_clock_khz(&nativeIo,FxClockGpc);
            if(sampled) memoryKHz=fx_clock_khz(&nativeIo,FxClockMemory);
            FerroxRecordTrace(a,FxTraceClock,(gpcKHz || memoryKHz)?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                gpcKHz,memoryKHz);
            x=y=0;sampled=fx_native_temperature(&nativeIo,&x);
            FerroxRecordTrace(a,FxTraceTemperature,sampled?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                sampled?x:0,0);
            x=y=0;sampled=fx_native_tach(&nativeIo,&x,&y);
            FerroxRecordTrace(a,FxTraceTach,sampled?STATUS_SUCCESS:STATUS_DEVICE_NOT_READY,
                sampled?x:0,sampled?y:0);
            /* Read-only, stack-scoped GPIO backend. No DDC writes. */
            a->ddc.context=&nativeIo;a->ddc.sample=SampleNativeHpd;
            DiscoverOutputs(a, dx, resources.device);
            (void)fx_init_board(&init,a->topology.count);
            RtlZeroMemory(&a->ddc,sizeof(a->ddc));
            /* A reset observed before ownership acquisition cancels it. */
            if (InterlockedCompareExchange(&a->resetRequested, 0, 0))
                status = STATUS_DEVICE_NOT_READY;
            else
                status = AcquirePost(&a->display, dx, &resources, &a->resetRequested, MapPost);
            FerroxRecordTrace(a,FxTracePost,status,a->display.info.Width,a->display.info.Height);
            (void)fx_init_post(&init,NT_SUCCESS(status));
            if (NT_SUCCESS(status)) {
                verified |= FxGatePost;
                a->topology.sourceWidth = a->display.info.Width;
                a->topology.sourceHeight = a->display.info.Height;
                a->topology.firmwareTarget = a->display.info.TargetId;
            }
        }
        (void)fx_init_finish(&init,InterlockedCompareExchange(&a->resetRequested,0,0));
        DbgPrintEx(DPFLTR_IHVVIDEO_ID,DPFLTR_INFO_LEVEL,
            "FerroxInit v=1 id=%u stage=%u evidence=%x cold-init=blocked engines=unqualified\n",
            a->traceId,(UINT)init.stage,init.evidence);
        InvalidateDisplay(a);
        // No display start until the remaining VidPN and present contracts exist.
        if (InterlockedCompareExchange(&a->resetRequested,0,0))
            status = STATUS_DEVICE_NOT_READY;
        else if (NT_SUCCESS(status)) status = STATUS_NOT_SUPPORTED;
        fx_transition(&a->phase, FxFail);
        FerroxRecordTrace(a,FxTraceStartResult,status,verified,fx_display_missing(verified));
    }
    Leave(a);
    return status;
}

static NTSTATUS Stop(PVOID context)
{
    ADAPTER *a = context;
    int stopped;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    stopped = fx_transition(&a->phase, FxStop);
    if (stopped) InvalidateDisplay(a);
    FerroxRecordTrace(a,FxTraceStop,stopped ? STATUS_SUCCESS : STATUS_INVALID_DEVICE_STATE,0,0);
    Leave(a);
    return stopped ? STATUS_SUCCESS : STATUS_INVALID_DEVICE_STATE;
}

static NTSTATUS Remove(PVOID context)
{
    ADAPTER *a = context;
    if (!a || KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    ExWaitForRundownProtectionRelease(&a->lifetime);
    fx_transition(&a->phase, FxRemove);
    InvalidateDisplay(a);
    FerroxRecordTrace(a,FxTraceRemove,STATUS_SUCCESS,0,0);
    ExFreePoolWithTag(a, 'xreF');
    return STATUS_SUCCESS;
}

static NTSTATUS Power(PVOID context, ULONG uid, DEVICE_POWER_STATE state, POWER_ACTION action)
{
    ADAPTER *a = context;
    UNREFERENCED_PARAMETER(action);
    if (state < PowerDeviceD0 || state > PowerDeviceD3) return STATUS_INVALID_PARAMETER;
    if (uid != DISPLAY_ADAPTER_HW_ID) return STATUS_SUCCESS; // No active child to power.
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    // Always discard cached state on a power notification. Returning
    // NOT_SUPPORTED does not prove hardware stayed in D0.
    (void)fx_transition(&a->phase, state == PowerDeviceD0 ? FxResume : FxSuspend);
    InvalidateDisplay(a);
    FerroxRecordTrace(a,FxTracePower,STATUS_NOT_SUPPORTED,(ULONG)state,0);
    Leave(a);
    // Gate access conservatively. No GF110 power programming or resume yet.
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS ReleaseDisplay(PVOID context, UINT target, DXGK_DISPLAY_INFORMATION *info)
{
    UNREFERENCED_PARAMETER(target);
    if (!info) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(info, sizeof(*info));
    // No verified active path. Decline handoff so Dxgkrnl performs ordinary stop.
    (void)Stop(context);
    return STATUS_NOT_SUPPORTED;
}

// No interrupt source enabled, reset sequence known or framebuffer retained.
// These high-IRQL paths must never touch pageable memory or adapter state.
#pragma warning(push)
#pragma warning(disable:4100)
static VOID Reset(PVOID context)
{
    ADAPTER *a = context;
    /* Nonpaged context, no wait, no MMIO and no claimed hardware reset.
     * Dxgkrnl must keep the adapter context alive for this callback. */
    if (a) InterlockedExchange(&a->resetRequested, 1);
}
static VOID Unload(VOID) {}
static BOOLEAN Interrupt(PVOID context, ULONG number) { return FALSE; }
static VOID Dpc(PVOID context) {}
static VOID SystemWrite(PVOID ctx, PVOID data, UINT w, UINT h, UINT stride, UINT x, UINT y) {}

#define REJECT(name, ...) static NTSTATUS name(__VA_ARGS__) { return STATUS_NOT_SUPPORTED; }
REJECT(Io, PVOID ctx, ULONG id, VIDEO_REQUEST_PACKET *packet)
REJECT(SystemEnable, PVOID ctx, UINT id, PDXGKARG_SYSTEM_DISPLAY_ENABLE_FLAGS flags,
    UINT *w, UINT *h, D3DDDIFORMAT *format)
REJECT(SetPointerPosition, HANDLE adapter, const DXGKARG_SETPOINTERPOSITION *args)
REJECT(SetPointerShape, HANDLE adapter, const DXGKARG_SETPOINTERSHAPE *args)
REJECT(RecommendFunctionalVidPn, HANDLE adapter, const DXGKARG_RECOMMENDFUNCTIONALVIDPN *args)
REJECT(EnumVidPnCofuncModality, HANDLE adapter, const DXGKARG_ENUMVIDPNCOFUNCMODALITY *args)
REJECT(SetVidPnSourceVisibility, HANDLE adapter, const DXGKARG_SETVIDPNSOURCEVISIBILITY *args)
REJECT(CommitVidPn, HANDLE adapter, const DXGKARG_COMMITVIDPN *args)
REJECT(UpdateActiveVidPnPresentPath, HANDLE adapter, const DXGKARG_UPDATEACTIVEVIDPNPRESENTPATH *args)
REJECT(QueryVidPnHWCapability, HANDLE adapter, DXGKARG_QUERYVIDPNHWCAPABILITY *args)
#pragma warning(pop)

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT object, PUNICODE_STRING path)
{
    KMDDOD_INITIALIZATION_DATA d = {0};
    d.Version = DXGKDDI_INTERFACE_VERSION_WIN8;
    d.DxgkDdiAddDevice = Add;
    d.DxgkDdiStartDevice = Start;
    d.DxgkDdiStopDevice = Stop;
    d.DxgkDdiResetDevice = Reset;
    d.DxgkDdiRemoveDevice = Remove;
    d.DxgkDdiDispatchIoRequest = Io;
    d.DxgkDdiInterruptRoutine = Interrupt;
    d.DxgkDdiDpcRoutine = Dpc;
    d.DxgkDdiQueryChildRelations = Relations;
    d.DxgkDdiQueryChildStatus = Child;
    d.DxgkDdiQueryDeviceDescriptor = Descriptor;
    d.DxgkDdiSetPowerState = Power;
    d.DxgkDdiUnload = Unload;
    d.DxgkDdiQueryAdapterInfo = QueryAdapterInfo;
    d.DxgkDdiSetPointerPosition = SetPointerPosition;
    d.DxgkDdiSetPointerShape = SetPointerShape;
    d.DxgkDdiIsSupportedVidPn = IsSupportedVidPn;
    d.DxgkDdiRecommendFunctionalVidPn = RecommendFunctionalVidPn;
    d.DxgkDdiEnumVidPnCofuncModality = EnumVidPnCofuncModality;
    d.DxgkDdiSetVidPnSourceVisibility = SetVidPnSourceVisibility;
    d.DxgkDdiCommitVidPn = CommitVidPn;
    d.DxgkDdiUpdateActiveVidPnPresentPath = UpdateActiveVidPnPresentPath;
    d.DxgkDdiRecommendMonitorModes = RecommendMonitorModes;
    d.DxgkDdiQueryVidPnHWCapability = QueryVidPnHWCapability;
    d.DxgkDdiPresentDisplayOnly = PresentDisplayOnly;
    d.DxgkDdiStopDeviceAndReleasePostDisplayOwnership = ReleaseDisplay;
    d.DxgkDdiSystemDisplayEnable = SystemEnable;
    d.DxgkDdiSystemDisplayWrite = SystemWrite;
    return DxgkInitializeDisplayOnlyDriver(object, path, &d);
}
