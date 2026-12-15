#pragma once
#include <initguid.h>
#include <wdmguid.h>
#include "../../include/gtx570/gf110_probe.h"
#include "../../include/gtx570/pcie_link.h"

typedef struct {
    FERROX_RANGE ranges[FERROX_MAX_RANGES];
    unsigned count, device, boot0;
    unsigned barRaw, barLength;
    ULONGLONG barCpu;
    FX_PCIE_LINK link;
    unsigned linkValid;
    unsigned subsystemVendor,subsystemDevice,revision,identifyStep;
} FX_RESOURCES;

static IO_COMPLETION_ROUTINE BusQueryComplete;
static NTSTATUS BusQueryComplete(PDEVICE_OBJECT device, PIRP irp, PVOID context)
{
    UNREFERENCED_PARAMETER(device);
    UNREFERENCED_PARAMETER(irp);
    KeSetEvent((PKEVENT)context, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

/* Query the PCI bus-owned PDO directly rather than re-entering our own
 * top-of-stack PnP path during DxgkDdiStartDevice. PDO is borrowed from
 * Dxgkrnl for the adapter lifetime. Keep IRP/event live until completion. */
_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS TranslatePage(PDEVICE_OBJECT pdo, ULONG bar, PHYSICAL_ADDRESS *cpu)
{
    BUS_INTERFACE_STANDARD bus = {0};
    PIRP irp = IoAllocateIrp(pdo->StackSize, FALSE);
    NTSTATUS status = STATUS_INSUFFICIENT_RESOURCES;
    if (irp) {
        KEVENT done;
        PIO_STACK_LOCATION sp = IoGetNextIrpStackLocation(irp);
        KeInitializeEvent(&done, NotificationEvent, FALSE);
        sp->MajorFunction = IRP_MJ_PNP;
        sp->MinorFunction = IRP_MN_QUERY_INTERFACE;
        sp->Parameters.QueryInterface.InterfaceType = &GUID_BUS_INTERFACE_STANDARD;
        sp->Parameters.QueryInterface.Size = sizeof(bus);
        sp->Parameters.QueryInterface.Version = 1;
        sp->Parameters.QueryInterface.Interface = (PINTERFACE)&bus;
        sp->Parameters.QueryInterface.InterfaceSpecificData = NULL;
        irp->IoStatus.Status = STATUS_NOT_SUPPORTED;
        IoSetCompletionRoutine(irp, BusQueryComplete, &done, TRUE, TRUE, TRUE);
        status = IoCallDriver(pdo, irp);
        if (status == STATUS_PENDING)
            KeWaitForSingleObject(&done, Executive, KernelMode, FALSE, NULL);
        status = irp->IoStatus.Status;
        IoFreeIrp(irp);
        if (NT_SUCCESS(status)) {
            ULONG space = 0;
            PHYSICAL_ADDRESS raw;
            raw.QuadPart = bar;
            status = STATUS_DEVICE_CONFIGURATION_ERROR;
            if (bus.InterfaceDereference) {
                if (bus.Size >= sizeof(bus) && bus.Version == 1 && bus.TranslateBusAddress &&
                    bus.TranslateBusAddress(bus.Context, raw, PAGE_SIZE, &space, cpu) &&
                    space == 0 && cpu->QuadPart > 0)
                    status = STATUS_SUCCESS;
                bus.InterfaceDereference(bus.Context);
            }
        }
    }
    return status;
}

static BOOLEAN CollectRanges(PCM_RESOURCE_LIST list, FX_RESOURCES *out)
{
    PCM_PARTIAL_RESOURCE_LIST resources;
    ULONG i;
    out->count = 0;
    if (!list || list->Count != 1) return FALSE;
    resources = &list->List[0].PartialResourceList;
    for (i = 0; i < resources->Count; ++i) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR r = &resources->PartialDescriptors[i];
        FERROX_RANGE *range;
        if (r->Type == CmResourceTypeMemoryLarge) return FALSE;
        if (r->Type == CmResourceTypeDeviceSpecific && i != resources->Count - 1)
            return FALSE;
        if (r->Type != CmResourceTypeMemory) continue;
        if (out->count == FERROX_MAX_RANGES) return FALSE;
        range = &out->ranges[out->count++];
        range->start = (ULONGLONG)r->u.Memory.Start.QuadPart;
        range->length = r->u.Memory.Length;
        range->registers = r->ShareDisposition == CmResourceShareDeviceExclusive &&
            !(r->Flags & ~(CM_RESOURCE_MEMORY_BAR | CM_RESOURCE_MEMORY_READ_ONLY));
        range->framebuffer = r->ShareDisposition == CmResourceShareDeviceExclusive &&
            (r->Flags & CM_RESOURCE_MEMORY_PREFETCHABLE) &&
            !(r->Flags & ~(CM_RESOURCE_MEMORY_BAR | CM_RESOURCE_MEMORY_PREFETCHABLE |
                           CM_RESOURCE_MEMORY_COMBINEDWRITE));
    }
    return TRUE;
}

_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS IdentifyAdapter(DXGKRNL_INTERFACE *dx, PDEVICE_OBJECT pdo, FX_RESOURCES *out, volatile LONG *reset)
{
    DXGK_DEVICE_INFO info = {0};
    PCI_COMMON_CONFIG pci = {0};
    PHYSICAL_ADDRESS cpu = {0};
    ULONG bytes = 0, bar, boot;
    volatile ULONG *page;
    const FERROX_RANGE *barRange;
    NTSTATUS status;

    C_ASSERT(PAGE_SIZE == 4096 && FERROX_PMC_BOOT0 == 0);
    C_ASSERT(sizeof(pci) == 256 && PCI_CAPABILITY_ID_POWER_MANAGEMENT == 1);
    if (!reset || InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    out->identifyStep=1;
    status = dx->DxgkCbGetDeviceInformation(dx->DeviceHandle, &info);
    if (!NT_SUCCESS(status)) return status;
    if (info.PhysicalDeviceObject != pdo || !CollectRanges(info.TranslatedResourceList, out))
        return STATUS_DEVICE_CONFIGURATION_ERROR;

    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    out->identifyStep=2;
    status = dx->DxgkCbReadDeviceSpace(dx->DeviceHandle, DXGK_WHICHSPACE_CONFIG,
        &pci, 0, sizeof(pci), &bytes);
    if (!NT_SUCCESS(status)) return status;
    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    if (bytes != sizeof(pci)) return STATUS_DEVICE_DATA_ERROR;
    if (!ferrox_pci_match(pci.VendorID, pci.DeviceID, pci.BaseClass) ||
        pci.SubClass != 0 || (pci.HeaderType & 0x7f)) return STATUS_NOT_SUPPORTED;
    out->identifyStep=3;
    if (!(pci.Command & PCI_ENABLE_MEMORY_SPACE) ||
        !(pci.Status & PCI_STATUS_CAPABILITIES_LIST) ||
        !ferrox_d0((const UCHAR *)&pci, bytes, pci.u.type0.CapabilitiesPtr))
        return STATUS_DEVICE_NOT_READY;

    out->device = pci.DeviceID;
    out->subsystemVendor=pci.u.type0.SubVendorID;
    out->subsystemDevice=pci.u.type0.SubSystemID;
    out->revision=pci.RevisionID;
    out->identifyStep=4;
    out->linkValid=(unsigned)fx_pcie_link((const unsigned char *)&pci,bytes,pci.u.type0.CapabilitiesPtr,&out->link);
    bar = pci.u.type0.BaseAddresses[0];
    if (!bar || (bar & (PAGE_SIZE - 1))) return STATUS_DEVICE_CONFIGURATION_ERROR;
    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    out->identifyStep=5;
    status = TranslatePage(pdo, bar, &cpu);
    if (!NT_SUCCESS(status)) return status;
    barRange=ferrox_bar0(bar,(ULONGLONG)cpu.QuadPart,out->ranges,out->count);
    if (!barRange) return STATUS_DEVICE_CONFIGURATION_ERROR;
    out->barRaw=bar;out->barCpu=(ULONGLONG)cpu.QuadPart;out->barLength=barRange->length;

    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    out->identifyStep=6;
    page = MmMapIoSpaceEx(cpu, PAGE_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    if (!page) return STATUS_INSUFFICIENT_RESOURCES;
    if (InterlockedCompareExchange(reset,0,0)) {
        MmUnmapIoSpace((PVOID)page, PAGE_SIZE);
        return STATUS_DEVICE_NOT_READY;
    }
    out->identifyStep=7;
    boot = READ_REGISTER_ULONG(page);
    if (boot != READ_REGISTER_ULONG(page)) boot=0xffffffffu;
    out->boot0 = boot;
    MmUnmapIoSpace((PVOID)page, PAGE_SIZE);
    if (InterlockedCompareExchange(reset,0,0)) return STATUS_DEVICE_NOT_READY;
    DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL,
        "Ferrox PCI %04x:%04x BAR0 translated BOOT0=%08lx chipset=%03lx\n",
        pci.VendorID, pci.DeviceID, boot, (boot >> 20) & 0x1ff);
    if (!ferrox_boot0_match(boot)) return STATUS_DEVICE_HARDWARE_ERROR;
    out->identifyStep=8;
    return STATUS_SUCCESS;
}
