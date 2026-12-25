#pragma once
#include "../../include/gtx570/framebuffer.h"

static void *MapPost(unsigned long long address, unsigned bytes)
{
    PHYSICAL_ADDRESS pa;
    pa.QuadPart = (LONGLONG)address;
    return MmMapIoSpaceEx(pa, bytes, PAGE_READONLY | PAGE_NOCACHE);
}

static void UnmapPost(void *mapping, unsigned bytes)
{
    MmUnmapIoSpace(mapping, bytes);
}

/* Pixels only. Prefer write combining, fall back to uncached. */
static void *MapPostWritable(unsigned long long address, unsigned bytes)
{
    PHYSICAL_ADDRESS pa;
    void *p;
    pa.QuadPart = (LONGLONG)address;
    p = MmMapIoSpaceEx(pa, bytes, PAGE_READWRITE | PAGE_WRITECOMBINE);
    return p ? p : MmMapIoSpaceEx(pa, bytes, PAGE_READWRITE | PAGE_NOCACHE);
}

typedef struct {
    DXGK_DISPLAY_INFORMATION info;
    BOOLEAN acquired;
    FX_FRAME frame;
} POST_DISPLAY;

_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS AcquirePost(POST_DISPLAY *display, DXGKRNL_INTERFACE *dx,
    const FX_RESOURCES *resources, volatile LONG *reset, FX_MAP map)
{
    DXGK_DISPLAY_INFORMATION *info = &display->info;
    FX_POST post = {0};
    NTSTATUS status;
    if (!reset || InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    if (display->acquired || dx->Version < DXGKDDI_INTERFACE_VERSION_WIN8 ||
        dx->Size < RTL_SIZEOF_THROUGH_FIELD(DXGKRNL_INTERFACE, DxgkCbAcquirePostDisplayOwnership) ||
        !dx->DxgkCbAcquirePostDisplayOwnership) return STATUS_NOT_SUPPORTED;
    info->TargetId = D3DDDI_ID_UNINITIALIZED;
    status = dx->DxgkCbAcquirePostDisplayOwnership(dx->DeviceHandle, info);
    if (status != STATUS_SUCCESS) return NT_SUCCESS(status) ? STATUS_UNSUCCESSFUL : status;
    display->acquired = TRUE;
    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    if (!info->Width || info->PhysicAddress.QuadPart <= 0)
        return STATUS_DEVICE_NOT_READY;
    switch (info->ColorFormat) {
    case D3DDDIFMT_X8R8G8B8: post.layout.format = FxBgrx; break;
    case D3DDDIFMT_A8R8G8B8: post.layout.format = FxBgra; break;
    default: return STATUS_NOT_SUPPORTED;
    }
    post.layout.width = info->Width;
    post.layout.height = info->Height;
    post.layout.pitch = info->Pitch;
    post.physical = (ULONGLONG)info->PhysicAddress.QuadPart;
    post.target = info->TargetId;
    post.acpi = info->AcpiId;
    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    if (!fx_frame_attach(&display->frame, &post, resources->ranges, resources->count,
                         map, UnmapPost))
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    if (InterlockedCompareExchange(reset,0,0)) {
        fx_frame_detach(&display->frame);
        return STATUS_DEVICE_NOT_READY;
    }
    DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL,
        "Ferrox POST %ux%u pitch=%u format=%u target=%u mapped %s\n",
        info->Width, info->Height, info->Pitch, (UINT)info->ColorFormat, info->TargetId,
        map == MapPost ? "read-only" : "writable");
    return STATUS_SUCCESS;
}

/* Local cleanup only. Failed start preserves the firmware mode and pixels.
 * A successful PnP handoff would also require visible, verified scanout. */
static VOID DropPost(POST_DISPLAY *display)
{
    fx_frame_detach(&display->frame);
    RtlZeroMemory(&display->info, sizeof(display->info));
    display->acquired = FALSE;
}
