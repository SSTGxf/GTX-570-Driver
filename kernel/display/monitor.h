#pragma once

/* Only ask Dxgkrnl for the expansion ROM. Never enable decoding ourselves
 * or execute image contents. Failure does not prevent the POST diagnostic. */
_IRQL_requires_(PASSIVE_LEVEL)
static VOID DiscoverOutputs(ADAPTER *a, DXGKRNL_INTERFACE *dx, unsigned device)
{
    UCHAR header[3] = {0};
    ULONG bytes = 0, size;
    UCHAR *rom;
    NTSTATUS status;
    RtlZeroMemory(&a->topology, sizeof(a->topology));
    if (InterlockedCompareExchange(&a->resetRequested,0,0)) return;
    status = dx->DxgkCbReadDeviceSpace(dx->DeviceHandle, DXGK_WHICHSPACE_ROM,
        header, 0, sizeof(header), &bytes);
    if (status != STATUS_SUCCESS || bytes != sizeof(header) ||
        header[0] != 0x55 || header[1] != 0xaa || !header[2]) return;
    size = 512u * header[2];
    rom = ExAllocatePool2(POOL_FLAG_PAGED, size, 'breF');
    if (!rom) return;
    if (InterlockedCompareExchange(&a->resetRequested,0,0)) {
        ExFreePoolWithTag(rom, 'breF');return;
    }
    bytes = 0;
    status = dx->DxgkCbReadDeviceSpace(dx->DeviceHandle, DXGK_WHICHSPACE_ROM,
        rom, 0, size, &bytes);
    if (!InterlockedCompareExchange(&a->resetRequested,0,0) &&
        status == STATUS_SUCCESS && bytes == size &&
        fx_rom_identity(rom,bytes,device,NULL,NULL)) {
        FerroxRecordTrace(a,FxTraceRom,STATUS_SUCCESS,bytes,fx_rom_crc32(rom,bytes));
    } else {
        FerroxRecordTrace(a,FxTraceRom,STATUS_DEVICE_NOT_READY,0,0);
    }
    if (!InterlockedCompareExchange(&a->resetRequested,0,0) &&
        status == STATUS_SUCCESS && bytes == size &&
        fx_discover(&a->topology, rom, bytes, device)) {
        unsigned i;
        for (i = 0; i < a->topology.count; ++i) {
            const FX_TARGET *t = &a->topology.targets[i];
            FX_LINK link;
            if (InterlockedCompareExchange(&a->resetRequested,0,0)) break;
            link = fx_poll_monitor(&a->topology, t->id, &a->ddc, &a->scratch);
            FerroxRecordTrace(a,FxTraceHpd,link==FxUnobserved?STATUS_DEVICE_NOT_READY:STATUS_SUCCESS,t->id,(ULONG)link);
            DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL,
                "Ferrox DCB target=%u connector=%u heads=%x CCB=%u method=%u bus=%u HPDmask=%x resolved=%u link=%u\n",
                t->id, (UINT)t->connector, t->headMask, t->port, t->access,
                t->bus, t->hpdMask, t->hpdValid, (UINT)link);
        }
    }
    ExFreePoolWithTag(rom, 'breF');
}

static D3DKMDT_VIDEO_OUTPUT_TECHNOLOGY Technology(FX_CONNECTOR connector)
{
    switch (connector) {
    case FxVga: return D3DKMDT_VOT_HD15;
    case FxDvi: return D3DKMDT_VOT_DVI;
    case FxHdmi: return D3DKMDT_VOT_HDMI;
    case FxDp: return D3DKMDT_VOT_DISPLAYPORT_EXTERNAL;
    default: return D3DKMDT_VOT_OTHER;
    }
}

static NTSTATUS Relations(PVOID context, DXGK_CHILD_DESCRIPTOR *list, ULONG size)
{
    ADAPTER *a = context;
    unsigned i;
    NTSTATUS status = STATUS_DEVICE_NOT_READY;
    if (!list) return STATUS_INVALID_PARAMETER;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (!InterlockedCompareExchange(&a->resetRequested,0,0) && a->topology.count) {
        status = STATUS_BUFFER_TOO_SMALL;
        if (size == (a->topology.count + 1u) * sizeof(*list)) {
            RtlZeroMemory(list, size); // Includes the required final sentinel.
            for (i = 0; i < a->topology.count; ++i) {
                const FX_TARGET *t = &a->topology.targets[i];
                DXGK_CHILD_CAPABILITIES *caps = &list[i].ChildCapabilities;
                list[i].ChildDeviceType = TypeVideoOutput;
                list[i].ChildUid = t->id;
                caps->HpdAwareness = HpdAwarenessPolled;
                caps->Type.VideoOutput.InterfaceTechnology = Technology(t->connector);
                caps->Type.VideoOutput.MonitorOrientationAwareness = D3DKMDT_MOA_NONE;
            }
            status = STATUS_SUCCESS;
        }
    }
    Leave(a);
    return status;
}

static NTSTATUS Child(PVOID context, DXGK_CHILD_STATUS *child, BOOLEAN passive)
{
    ADAPTER *a = context;
    FX_MONITOR *m;
    NTSTATUS status = STATUS_INVALID_PARAMETER;
    UNREFERENCED_PARAMETER(passive); // Cache-only for both query types.
    if (!child) return STATUS_INVALID_PARAMETER;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (InterlockedCompareExchange(&a->resetRequested,0,0)) {
        Leave(a); return STATUS_DEVICE_NOT_READY;
    }
    m = fx_monitor(&a->topology, child->ChildUid);
    if (m && child->Type == StatusConnection) {
        status = STATUS_DEVICE_NOT_READY;
        if (m->link != FxUnobserved) {
            child->HotPlug.Connected = (BOOLEAN)(m->link == FxConnected);
            status = STATUS_SUCCESS;
        }
    } else if (m) status = STATUS_NOT_SUPPORTED;
    Leave(a);
    return status;
}

static NTSTATUS Descriptor(PVOID context, ULONG id, DXGK_DEVICE_DESCRIPTOR *desc)
{
    ADAPTER *a = context;
    FX_MONITOR *m;
    NTSTATUS status;
    if (!desc || !desc->DescriptorBuffer || !desc->DescriptorLength)
        return STATUS_INVALID_PARAMETER;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (InterlockedCompareExchange(&a->resetRequested,0,0)) {
        Leave(a); return STATUS_DEVICE_NOT_READY;
    }
    m = fx_monitor(&a->topology, id);
    if (!m) status = STATUS_GRAPHICS_CHILD_DESCRIPTOR_NOT_SUPPORTED;
    else if (m->link != FxConnected) status = STATUS_DEVICE_NOT_READY;
    else if (!m->bytes) status = STATUS_MONITOR_NO_DESCRIPTOR;
    else if (!fx_read_descriptor(m, desc->DescriptorOffset, desc->DescriptorLength,
                                 desc->DescriptorBuffer))
        status = STATUS_MONITOR_NO_MORE_DESCRIPTOR_DATA;
    else status = STATUS_SUCCESS;
    Leave(a);
    return status;
}

static NTSTATUS QueryAdapterInfo(HANDLE context, const DXGKARG_QUERYADAPTERINFO *args)
{
    DXGK_DRIVERCAPS caps = {0};
    UNREFERENCED_PARAMETER(context);
    if (!args) return STATUS_INVALID_PARAMETER;
    if (args->Type != DXGKQAITYPE_DRIVERCAPS) return STATUS_NOT_SUPPORTED;
    if (!args->pOutputData || args->OutputDataSize < sizeof(caps)) return STATUS_INVALID_PARAMETER;
    // DDI contract version only. No acceleration, rotation or POST handoff claims.
    caps.WDDMVersion = DXGKDDI_WDDMv1_2;
    RtlZeroMemory(args->pOutputData, args->OutputDataSize);
    RtlCopyMemory(args->pOutputData, &caps, sizeof(caps));
    return STATUS_SUCCESS;
}

static NTSTATUS RecommendMonitorModes(HANDLE context, const DXGKARG_RECOMMENDMONITORMODES *args)
{
    ADAPTER *a = context;
    FX_MONITOR *monitor;
    FX_MODE mode = {0};
    const FX_MODE *candidate;
    D3DKMDT_MONITOR_SOURCE_MODE *out = NULL;
    const DXGK_MONITORSOURCEMODESET_INTERFACE *ops;
    D3DKMDT_HMONITORSOURCEMODESET set;
    NTSTATUS status;
    if (!args || !args->pMonitorSourceModeSetInterface) return STATUS_INVALID_PARAMETER;
    ops = args->pMonitorSourceModeSetInterface;
    set = args->hMonitorSourceModeSet;
    if (!ops->pfnCreateNewModeInfo || !ops->pfnAddMode || !ops->pfnReleaseModeInfo)
        return STATUS_INVALID_PARAMETER;
    if (!Enter(a)) return STATUS_INVALID_DEVICE_STATE;
    if (InterlockedCompareExchange(&a->resetRequested,0,0)) {
        Leave(a); return STATUS_DEVICE_NOT_READY;
    }
    monitor = fx_monitor(&a->topology, args->VideoPresentTargetId);
    candidate = fx_candidate_mode(&a->topology, monitor, &a->scratch);
    if (candidate) mode = *candidate;
    Leave(a);
    // Do not hold an adapter lock across OS mode-set callbacks.
    if (!mode.pixelHz) return STATUS_DEVICE_NOT_READY;
    status = ops->pfnCreateNewModeInfo(set, &out);
    if (!NT_SUCCESS(status)) return status;
    RtlZeroMemory(&out->VideoSignalInfo, sizeof(out->VideoSignalInfo));
    out->VideoSignalInfo.VideoStandard = D3DKMDT_VSS_OTHER;
    out->VideoSignalInfo.ActiveSize.cx = mode.width;
    out->VideoSignalInfo.ActiveSize.cy = mode.height;
    out->VideoSignalInfo.TotalSize.cx = mode.totalX;
    out->VideoSignalInfo.TotalSize.cy = mode.totalY;
    out->VideoSignalInfo.PixelRate = mode.pixelHz;
    out->VideoSignalInfo.HSyncFreq.Numerator = mode.pixelHz;
    out->VideoSignalInfo.HSyncFreq.Denominator = mode.totalX;
    out->VideoSignalInfo.VSyncFreq.Numerator = mode.pixelHz;
    out->VideoSignalInfo.VSyncFreq.Denominator = mode.totalX * mode.totalY;
    out->VideoSignalInfo.ScanLineOrdering = D3DDDI_VSSLO_PROGRESSIVE;
    out->Origin = D3DKMDT_MCO_MONITORDESCRIPTOR;
    out->Preference = D3DKMDT_MP_NOTPREFERRED;
    out->ColorBasis = D3DKMDT_CB_SRGB;
    out->ColorCoeffDynamicRanges.FirstChannel = 8;
    out->ColorCoeffDynamicRanges.SecondChannel = 8;
    out->ColorCoeffDynamicRanges.ThirdChannel = 8;
    out->ColorCoeffDynamicRanges.FourthChannel = 0;
    status = ops->pfnAddMode(set, out);
    if (!NT_SUCCESS(status)) {
        NTSTATUS release = ops->pfnReleaseModeInfo(set, out);
        if (!NT_SUCCESS(release)) return release;
        if (status == STATUS_GRAPHICS_MODE_ALREADY_IN_MODESET) return STATUS_SUCCESS;
    }
    return status;
}
