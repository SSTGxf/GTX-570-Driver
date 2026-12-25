/* Ferrox firmware display miniport (FerroxDisplay.sys).
 *
 * Display only, on the linear framebuffer the board firmware left scanning
 * out. The CPU copies pixels. No GPU register is written: no mode set, clock,
 * fan, interrupt, DMA or engine programming. One source, one target, one mode.
 *
 * Separate binary from the read-only diagnostic (driver.c), which still
 * refuses to start. See docs/V060.md before binding. */
#define DXGKDDI_INTERFACE_VERSION 0x300E /* WDDM 1.2 structure layouts */
#include <ntddk.h>
#include <dispmprt.h>
#pragma warning(disable:4505) /* MapPost belongs to the diagnostic build. */
#include "hal.h"
#include "post.h"
#include "../../include/gtx570/native_gf110.h"
#include "../../include/gtx570/firmware_display.h"
C_ASSERT(DXGKDDI_INTERFACE_VERSION == DXGKDDI_INTERFACE_VERSION_WIN8);
C_ASSERT(sizeof(FX_RECT) == sizeof(RECT));
C_ASSERT(sizeof(FX_MOVE) == sizeof(D3DKMT_MOVE_RECT));
C_ASSERT(FIELD_OFFSET(FX_MOVE, dst) == FIELD_OFFSET(D3DKMT_MOVE_RECT, DestRect));

#define FX_PMC_DISPLAY 0x40000000u /* Display bit of FX_GF110_PMC_ENABLE. */

/* fixed-display.c */
NTSTATUS FerroxCountPaths(DXGKCB_QUERYVIDPNINTERFACE query, D3DKMDT_HVIDPN h, SIZE_T *count);
NTSTATUS FerroxInspectCommit(DXGKCB_QUERYVIDPNINTERFACE query, D3DKMDT_HVIDPN h,
    const FX_FIXED_PATH *fixed, int *active);
NTSTATUS FerroxEnumerateFixedModes(DXGKCB_QUERYVIDPNINTERFACE query,
    const DXGKARG_ENUMVIDPNCOFUNCMODALITY *args, const FX_FIXED_PATH *fixed);
VOID FerroxFirmwareSignal(D3DKMDT_VIDEO_SIGNAL_INFO *s, const FX_FIXED_PATH *fixed);

typedef struct {
    PDEVICE_OBJECT pdo; // Borrowed until Remove.
    EX_RUNDOWN_REF lifetime;
    KMUTEX mutex;
    DXGKRNL_INTERFACE dx; // Copied at Start; the caller's pointer is not retained.
    FX_RESOURCES resources;
    DXGK_DISPLAY_INFORMATION post;
    FX_FIRMWARE_DISPLAY display;
    FX_FIXED_PATH path;
    BOOLEAN started;
    BOOLEAN displayEngine; // Display enable bit was observed set at Start.
    BOOLEAN asleep;
} ADAPTER;

static VOID Log(const char *what, NTSTATUS status, ULONG x, ULONG y)
{
    DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL,
        "FerroxDisplay v=1 event=%s status=%08x x=%u y=%u\n", what, (UINT)status, x, y);
}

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
/* Entry for calls that only make sense on a started adapter. */
static BOOLEAN EnterStarted(ADAPTER *a)
{
    if (!Enter(a)) return FALSE;
    if (a->started) return TRUE;
    Leave(a);
    return FALSE;
}

static VOID CopyRow(void *to, const void *from, unsigned bytes)
{
    RtlCopyMemory(to, from, bytes);
}

/* One read-only DWORD through the BAR0 assignment validated at Start. */
static ULONG ReadBar0(const ADAPTER *a, ULONG reg)
{
    PHYSICAL_ADDRESS pa;
    volatile ULONG *page;
    ULONG value = ~0u, offset = reg & ~4095u;
    if (!a->resources.barCpu || a->resources.barLength < PAGE_SIZE ||
        offset > a->resources.barLength - PAGE_SIZE) return value;
    pa.QuadPart = (LONGLONG)(a->resources.barCpu + offset);
    page = MmMapIoSpaceEx(pa, PAGE_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    if (!page) return value;
    value = READ_REGISTER_ULONG(page + (reg & 4095u) / 4u);
    MmUnmapIoSpace((PVOID)page, PAGE_SIZE);
    return value;
}

/* Unmap and forget. Pixels are left alone unless the caller blacked them. */
static VOID Drop(ADAPTER *a)
{
    fx_frame_detach(&a->display.frame);
    RtlZeroMemory(&a->display, sizeof(a->display));
    RtlZeroMemory(&a->path, sizeof(a->path));
    RtlZeroMemory(&a->post, sizeof(a->post));
    RtlZeroMemory(&a->resources, sizeof(a->resources));
    a->started = a->displayEngine = a->asleep = FALSE;
}

static NTSTATUS Add(PDEVICE_OBJECT pdo, PVOID *context)
{
    ADAPTER *a;
    if (!context) return STATUS_INVALID_PARAMETER;
    *context = NULL;
    if (!pdo || KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    a = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*a), 'dreF'); // Zeroed.
    if (!a) return STATUS_INSUFFICIENT_RESOURCES;
    a->pdo = pdo;
    ExInitializeRundownProtection(&a->lifetime);
    KeInitializeMutex(&a->mutex, 0);
    *context = a;
    return STATUS_SUCCESS;
}

static NTSTATUS Start(PVOID context, DXGK_START_INFO *start,
    DXGKRNL_INTERFACE *dx, ULONG *views, ULONG *children)
{
    ADAPTER *a = context;
    volatile LONG reset = 0;
    POST_DISPLAY post = {0};
    ULONG engines;
    NTSTATUS status;
    UNREFERENCED_PARAMETER(start);
    if (views) *views = 0;
    if (children) *children = 0;
    if (!a || !views || !children) return STATUS_INVALID_PARAMETER;
    if (!dx || dx->Version < DXGKDDI_INTERFACE_VERSION_WIN8 ||
        dx->Size < RTL_SIZEOF_THROUGH_FIELD(DXGKRNL_INTERFACE, DxgkCbAcquirePostDisplayOwnership) ||
        !dx->DxgkCbReadDeviceSpace || !dx->DxgkCbGetDeviceInformation ||
        !dx->DxgkCbQueryVidPnInterface || !Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (a->started) {
        Leave(a);
        return STATUS_INVALID_DEVICE_STATE;
    }
    RtlZeroMemory(&a->dx, sizeof(a->dx));
    RtlCopyMemory(&a->dx, dx, min(sizeof(a->dx), (SIZE_T)dx->Size));

    /* Refuse anything that is not a confirmed GF110 before touching display. */
    status = IdentifyAdapter(&a->dx, a->pdo, &a->resources, &reset);
    Log("identify", status, a->resources.device, a->resources.boot0);
    if (!NT_SUCCESS(status)) goto fail;
    engines = ReadBar0(a, FX_GF110_PMC_ENABLE);
    a->displayEngine = (BOOLEAN)(engines != ~0u && (engines & FX_PMC_DISPLAY));
    Log("engines", STATUS_SUCCESS, engines, a->displayEngine);

    /* Fails when another adapter owns the boot display: Windows then reports
     * zero width and there is no surface to use. */
    status = AcquirePost(&post, &a->dx, &a->resources, &reset, MapPostWritable);
    Log("post", status, post.info.Width, post.info.Height);
    if (!NT_SUCCESS(status)) goto fail;
    a->post = post.info;
    a->display.frame = post.frame; // Ownership of the mapping moves here.
    if (!fx_firmware_open(&a->display) || !fx_firmware_path(&a->path, &a->display.frame)) {
        status = STATUS_DEVICE_CONFIGURATION_ERROR;
        goto fail;
    }
    a->started = TRUE;
    *views = 1;
    *children = 1;
    status = STATUS_SUCCESS;
    goto done;
fail:
    if (!a->display.frame.owned) DropPost(&post);
    Drop(a);
done:
    Log("start", status, *views, *children);
    Leave(a);
    return status;
}

static NTSTATUS Stop(PVOID context)
{
    ADAPTER *a = context;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    Drop(a);
    Log("stop", STATUS_SUCCESS, 0, 0);
    Leave(a);
    return STATUS_SUCCESS;
}

/* The firmware mode never changed, so the original description is still true
 * and the next driver (usually Microsoft's basic display) can take over. */
static NTSTATUS ReleaseDisplay(PVOID context, UINT target, DXGK_DISPLAY_INFORMATION *info)
{
    ADAPTER *a = context;
    if (!info) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(info, sizeof(*info));
    if (target != FX_FIRMWARE_TARGET) return STATUS_INVALID_PARAMETER;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    fx_firmware_black(&a->display);
    *info = a->post;
    Drop(a);
    Log("release", STATUS_SUCCESS, info->Width, info->Height);
    Leave(a);
    return STATUS_SUCCESS;
}

static NTSTATUS Remove(PVOID context)
{
    ADAPTER *a = context;
    if (!a || KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    ExWaitForRundownProtectionRelease(&a->lifetime);
    Drop(a);
    ExFreePoolWithTag(a, 'dreF');
    return STATUS_SUCCESS;
}

/* Sleep: stop writing before power goes away. Resume: write again only if the
 * card answers as the same GF110 and its display engine is still enabled.
 * Ferrox cannot re-run the video BIOS, so a card that lost its mode stays
 * dark instead of being written to. */
static NTSTATUS Power(PVOID context, ULONG uid, DEVICE_POWER_STATE state, POWER_ACTION action)
{
    ADAPTER *a = context;
    UNREFERENCED_PARAMETER(action);
    if (state < PowerDeviceD0 || state > PowerDeviceD3) return STATUS_INVALID_PARAMETER;
    if (uid != DISPLAY_ADAPTER_HW_ID) return STATUS_SUCCESS; // No monitor power control.
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (a->started) {
        if (state != PowerDeviceD0) {
            fx_firmware_power(&a->display, 0);
            a->asleep = TRUE;
        } else if (a->asleep) {
            ULONG boot = ReadBar0(a, FERROX_PMC_BOOT0);
            ULONG engines = ReadBar0(a, FX_GF110_PMC_ENABLE);
            BOOLEAN usable = (BOOLEAN)(boot == a->resources.boot0 && engines != ~0u &&
                (!a->displayEngine || (engines & FX_PMC_DISPLAY)));
            fx_firmware_power(&a->display, usable);
            a->asleep = FALSE;
            Log("resume", usable ? STATUS_SUCCESS : STATUS_DEVICE_NOT_READY, boot, engines);
        }
    }
    Leave(a);
    return STATUS_SUCCESS;
}

static NTSTATUS Relations(PVOID context, DXGK_CHILD_DESCRIPTOR *list, ULONG size)
{
    UNREFERENCED_PARAMETER(context);
    if (!list || size < 2 * sizeof(*list)) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(list, size); // Includes the required final sentinel.
    list[0].ChildDeviceType = TypeVideoOutput;
    list[0].ChildUid = FX_FIRMWARE_TARGET;
    list[0].ChildCapabilities.HpdAwareness = HpdAwarenessInterruptible;
    list[0].ChildCapabilities.Type.VideoOutput.InterfaceTechnology = D3DKMDT_VOT_OTHER;
    list[0].ChildCapabilities.Type.VideoOutput.MonitorOrientationAwareness = D3DKMDT_MOA_NONE;
    return STATUS_SUCCESS;
}

/* No hotplug detection. The firmware surface is reported as connected. */
static NTSTATUS Child(PVOID context, DXGK_CHILD_STATUS *child, BOOLEAN passive)
{
    ADAPTER *a = context;
    UNREFERENCED_PARAMETER(passive);
    if (!child || child->ChildUid != FX_FIRMWARE_TARGET) return STATUS_INVALID_PARAMETER;
    if (child->Type != StatusConnection) return STATUS_NOT_SUPPORTED;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    child->HotPlug.Connected = a->started;
    Leave(a);
    return STATUS_SUCCESS;
}

/* The monitor is not read, so no descriptor is claimed. */
static NTSTATUS Descriptor(PVOID context, ULONG id, DXGK_DEVICE_DESCRIPTOR *desc)
{
    UNREFERENCED_PARAMETER(context);
    UNREFERENCED_PARAMETER(id);
    UNREFERENCED_PARAMETER(desc);
    return STATUS_GRAPHICS_CHILD_DESCRIPTOR_NOT_SUPPORTED;
}

static NTSTATUS QueryAdapterInfo(HANDLE context, const DXGKARG_QUERYADAPTERINFO *args)
{
    DXGK_DRIVERCAPS *caps;
    UNREFERENCED_PARAMETER(context);
    if (!args) return STATUS_INVALID_PARAMETER;
    if (args->Type != DXGKQAITYPE_DRIVERCAPS) return STATUS_NOT_SUPPORTED;
    if (!args->pOutputData || args->OutputDataSize < sizeof(*caps)) return STATUS_BUFFER_TOO_SMALL;
    caps = args->pOutputData;
    RtlZeroMemory(caps, sizeof(*caps));
    caps->WDDMVersion = DXGKDDI_WDDMv1_2;
    caps->HighestAcceptableAddress.QuadPart = -1;
    caps->SupportNonVGA = TRUE; // ReleaseDisplay hands the surface back.
    return STATUS_SUCCESS;
}

static NTSTATUS IsSupportedVidPn(HANDLE context, DXGKARG_ISSUPPORTEDVIDPN *args)
{
    ADAPTER *a = context;
    SIZE_T n = 0;
    NTSTATUS status;
    if (!args) return STATUS_INVALID_PARAMETER;
    args->IsVidPnSupported = FALSE;
    if (!args->hDesiredVidPn) {
        args->IsVidPnSupported = TRUE;
        return STATUS_SUCCESS;
    }
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    status = FerroxCountPaths(a->dx.DxgkCbQueryVidPnInterface, args->hDesiredVidPn, &n);
    Leave(a);
    if (!NT_SUCCESS(status)) return status;
    args->IsVidPnSupported = (BOOLEAN)(n <= 1);
    return STATUS_SUCCESS;
}

static NTSTATUS EnumVidPnCofuncModality(HANDLE context, const DXGKARG_ENUMVIDPNCOFUNCMODALITY *args)
{
    ADAPTER *a = context;
    NTSTATUS status;
    if (!args) return STATUS_INVALID_PARAMETER;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    status = FerroxEnumerateFixedModes(a->dx.DxgkCbQueryVidPnInterface, args, &a->path);
    if (!NT_SUCCESS(status)) Log("enumerate", status, (ULONG)args->EnumPivotType, 0);
    Leave(a);
    return status;
}

static NTSTATUS CommitVidPn(HANDLE context, const DXGKARG_COMMITVIDPN *args)
{
    ADAPTER *a = context;
    int active = 0;
    NTSTATUS status;
    if (!args) return STATUS_INVALID_PARAMETER;
    if (args->Flags.PathPoweredOff) return STATUS_SUCCESS;
    if (args->AffectedVidPnSourceId != 0) return STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_SOURCE;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    status = FerroxInspectCommit(a->dx.DxgkCbQueryVidPnInterface, args->hFunctionalVidPn,
        &a->path, &active);
    if (NT_SUCCESS(status)) {
        fx_firmware_commit(&a->display, active);
        status = STATUS_SUCCESS;
    }
    Log("commit", status, (ULONG)active, 0);
    Leave(a);
    return status;
}

static NTSTATUS SetVidPnSourceVisibility(HANDLE context, const DXGKARG_SETVIDPNSOURCEVISIBILITY *args)
{
    ADAPTER *a = context;
    if (!args || (args->VidPnSourceId != 0 && args->VidPnSourceId != D3DDDI_ID_ALL))
        return STATUS_INVALID_PARAMETER;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    fx_firmware_visible(&a->display, args->Visible != 0);
    Log("visible", STATUS_SUCCESS, args->Visible != 0, 0);
    Leave(a);
    return STATUS_SUCCESS;
}

/* Only the identity presentation this driver already performs. */
static NTSTATUS UpdateActiveVidPnPresentPath(HANDLE context, const DXGKARG_UPDATEACTIVEVIDPNPRESENTPATH *args)
{
    const D3DKMDT_VIDPN_PRESENT_PATH *p;
    ADAPTER *a = context;
    if (!args) return STATUS_INVALID_PARAMETER;
    p = &args->VidPnPresentPathInfo;
    if (p->VidPnSourceId != 0 || p->VidPnTargetId != FX_FIRMWARE_TARGET) return STATUS_INVALID_PARAMETER;
    if (p->GammaRamp.Type != D3DDDI_GAMMARAMP_DEFAULT) return STATUS_GRAPHICS_GAMMA_RAMP_NOT_SUPPORTED;
    if ((p->ContentTransformation.Rotation != D3DKMDT_VPPR_IDENTITY &&
         p->ContentTransformation.Rotation != D3DKMDT_VPPR_NOTSPECIFIED &&
         p->ContentTransformation.Rotation != D3DKMDT_VPPR_UNINITIALIZED) ||
        (p->ContentTransformation.Scaling != D3DKMDT_VPPS_IDENTITY &&
         p->ContentTransformation.Scaling != D3DKMDT_VPPS_CENTERED &&
         p->ContentTransformation.Scaling != D3DKMDT_VPPS_NOTSPECIFIED &&
         p->ContentTransformation.Scaling != D3DKMDT_VPPS_UNINITIALIZED))
        return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    a->display.full = 1;
    Leave(a);
    return STATUS_SUCCESS;
}

static NTSTATUS RecommendMonitorModes(HANDLE context, const DXGKARG_RECOMMENDMONITORMODES *args)
{
    ADAPTER *a = context;
    const DXGK_MONITORSOURCEMODESET_INTERFACE *ops;
    D3DKMDT_MONITOR_SOURCE_MODE *mode = NULL;
    FX_FIXED_PATH path;
    NTSTATUS status;
    if (!args || !args->pMonitorSourceModeSetInterface) return STATUS_INVALID_PARAMETER;
    ops = args->pMonitorSourceModeSetInterface;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    path = a->path;
    Leave(a);
    status = ops->pfnCreateNewModeInfo(args->hMonitorSourceModeSet, &mode);
    if (!NT_SUCCESS(status)) return status;
    FerroxFirmwareSignal(&mode->VideoSignalInfo, &path);
    mode->Origin = D3DKMDT_MCO_DRIVER;
    mode->Preference = D3DKMDT_MP_PREFERRED;
    mode->ColorBasis = D3DKMDT_CB_SRGB;
    mode->ColorCoeffDynamicRanges.FirstChannel = 8;
    mode->ColorCoeffDynamicRanges.SecondChannel = 8;
    mode->ColorCoeffDynamicRanges.ThirdChannel = 8;
    mode->ColorCoeffDynamicRanges.FourthChannel = 8;
    status = ops->pfnAddMode(args->hMonitorSourceModeSet, mode);
    if (NT_SUCCESS(status)) return STATUS_SUCCESS;
    (void)ops->pfnReleaseModeInfo(args->hMonitorSourceModeSet, mode);
    return status == STATUS_GRAPHICS_MODE_ALREADY_IN_MODESET ? STATUS_SUCCESS : status;
}

/* Synchronous copy. The source is pinned for the call and never retained. */
static NTSTATUS PresentDisplayOnly(HANDLE context, const DXGKARG_PRESENT_DISPLAYONLY *args)
{
    ADAPTER *a = context;
    PMDL mdl = NULL;
    BOOLEAN locked = FALSE;
    const unsigned char *source;
    unsigned bytes;
    NTSTATUS status = STATUS_SUCCESS;
    if (!args || args->VidPnSourceId != 0 || !args->pSource || args->BytesPerPixel != 4 ||
        args->Pitch <= 0 || args->Flags.Value) return STATUS_INVALID_PARAMETER;
    if (!EnterStarted(a)) return STATUS_INVALID_DEVICE_STATE;
    if (!fx_firmware_writable(&a->display) || !a->display.active || !a->display.visible) goto done;
    bytes = fx_firmware_source_bytes(a->display.frame.post.layout, (unsigned)args->Pitch);
    if (!bytes) { status = STATUS_INVALID_PARAMETER; goto done; }
    mdl = IoAllocateMdl(args->pSource, bytes, FALSE, FALSE, NULL);
    if (!mdl) { status = STATUS_INSUFFICIENT_RESOURCES; goto done; }
    __try {
        MmProbeAndLockPages(mdl, (KPROCESSOR_MODE)((ULONG_PTR)args->pSource <=
            (ULONG_PTR)MM_USER_PROBE_ADDRESS ? UserMode : KernelMode), IoReadAccess);
        locked = TRUE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
    }
    if (!locked) goto done;
    source = MmGetSystemAddressForMdlSafe(mdl, NormalPagePriority | MdlMappingNoWrite | MdlMappingNoExecute);
    if (!source) { status = STATUS_INSUFFICIENT_RESOURCES; goto done; }
    __try {
        if (!fx_firmware_present(&a->display, source, bytes, (unsigned)args->Pitch,
                (const FX_MOVE *)args->pMoves, args->NumMoves,
                (const FX_RECT *)args->pDirtyRect, args->NumDirtyRects, CopyRow))
            status = STATUS_INVALID_PARAMETER;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        a->display.full = 1;
    }
    KeMemoryBarrier(); // Drain write-combining buffers.
done:
    if (locked) MmUnlockPages(mdl);
    if (mdl) IoFreeMdl(mdl);
    Leave(a);
    return status;
}

static NTSTATUS QueryVidPnHWCapability(HANDLE context, DXGKARG_QUERYVIDPNHWCAPABILITY *args)
{
    UNREFERENCED_PARAMETER(context);
    if (!args) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(&args->VidPnHWCaps, sizeof(args->VidPnHWCaps));
    return STATUS_SUCCESS;
}

/* Bugcheck screen. Any IRQL, nonpaged, no locks and no adapter state changes:
 * other processors are stopped, possibly while holding our mutex. */
static NTSTATUS SystemEnable(PVOID context, UINT target, PDXGKARG_SYSTEM_DISPLAY_ENABLE_FLAGS flags,
    UINT *width, UINT *height, D3DDDIFORMAT *format)
{
    ADAPTER *a = context;
    UNREFERENCED_PARAMETER(flags);
    if (!a || !width || !height || !format ||
        (target != FX_FIRMWARE_TARGET && target != D3DDDI_ID_UNINITIALIZED) ||
        !a->display.frame.owned || !a->display.frame.writable) return STATUS_UNSUCCESSFUL;
    *width = a->post.Width;
    *height = a->post.Height;
    *format = a->post.ColorFormat;
    return STATUS_SUCCESS;
}
static VOID SystemWrite(PVOID context, PVOID source, UINT width, UINT height, UINT stride, UINT x, UINT y)
{
    ADAPTER *a = context;
    if (a) fx_firmware_crash_write(&a->display.frame, source, width, height, stride, x, y);
}

#pragma warning(push)
#pragma warning(disable:4100)
/* Nothing to reset: the driver holds no GPU state beyond the firmware mode. */
static VOID Reset(PVOID context) {}
static VOID Unload(VOID) {}
static BOOLEAN Interrupt(PVOID context, ULONG number) { return FALSE; }
static VOID Dpc(PVOID context) {}
static NTSTATUS Io(PVOID context, ULONG id, VIDEO_REQUEST_PACKET *packet) { return STATUS_NOT_IMPLEMENTED; }
static NTSTATUS SetPointerPosition(HANDLE adapter, const DXGKARG_SETPOINTERPOSITION *args)
{
    /* Software cursor only. The OS may still ask for the pointer to be hidden. */
    return args && !args->Flags.Visible ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}
static NTSTATUS SetPointerShape(HANDLE adapter, const DXGKARG_SETPOINTERSHAPE *args) { return STATUS_NOT_IMPLEMENTED; }
static NTSTATUS RecommendFunctionalVidPn(HANDLE adapter, const DXGKARG_RECOMMENDFUNCTIONALVIDPN *args)
{
    return STATUS_GRAPHICS_NO_RECOMMENDED_FUNCTIONAL_VIDPN;
}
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
