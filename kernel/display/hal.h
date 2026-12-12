#pragma once
#include "../../include/gtx570/gf110_probe.h"

_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS IdentifyAdapter(DXGKRNL_INTERFACE *dx, PDEVICE_OBJECT pdo)
{
    DXGK_DEVICE_INFO info = {0};
    PCI_COMMON_CONFIG pci = {0};
    PCM_PARTIAL_RESOURCE_LIST resources;
    PHYSICAL_ADDRESS base = {0};
    ULONG bytes = 0, bar, i, boot;
    volatile ULONG *page;
    NTSTATUS status;

    status = dx->DxgkCbGetDeviceInformation(dx->DeviceHandle, &info);
    if (!NT_SUCCESS(status)) return status;
    if (info.PhysicalDeviceObject != pdo || !info.TranslatedResourceList ||
        info.TranslatedResourceList->Count != 1)
        return STATUS_DEVICE_CONFIGURATION_ERROR;

    status = dx->DxgkCbReadDeviceSpace(dx->DeviceHandle, DXGK_WHICHSPACE_CONFIG,
        &pci, 0, PCI_COMMON_HDR_LENGTH, &bytes);
    if (!NT_SUCCESS(status)) return status;
    if (bytes != PCI_COMMON_HDR_LENGTH) return STATUS_DEVICE_DATA_ERROR;
    if (!ferrox_pci_match(pci.VendorID, pci.DeviceID, pci.BaseClass) ||
        (pci.HeaderType & 0x7f) || !(pci.Command & PCI_ENABLE_MEMORY_SPACE))
        return STATUS_NOT_SUPPORTED;

    bar = pci.u.type0.BaseAddresses[0];
    resources = &info.TranslatedResourceList->List[0].PartialResourceList;
    for (i = 0; i < resources->Count; ++i) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR r = &resources->PartialDescriptors[i];
        if (r->Type != CmResourceTypeMemory || r->u.Memory.Start.QuadPart != bar)
            continue;
        if (base.QuadPart || (r->Flags & (CM_RESOURCE_MEMORY_PREFETCHABLE |
                CM_RESOURCE_MEMORY_WRITE_ONLY | CM_RESOURCE_MEMORY_COMBINEDWRITE |
                CM_RESOURCE_MEMORY_CACHEABLE)) ||
            !ferrox_bar0(bar, r->u.Memory.Start.QuadPart, r->u.Memory.Length))
            return STATUS_DEVICE_CONFIGURATION_ERROR;
        base = r->u.Memory.Start;
    }
    if (!base.QuadPart) return STATUS_DEVICE_CONFIGURATION_ERROR;

    C_ASSERT(PAGE_SIZE == 4096 && FERROX_PMC_BOOT0 == 0);
    page = MmMapIoSpaceEx(base, PAGE_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    if (!page) return STATUS_INSUFFICIENT_RESOURCES;
    boot = READ_REGISTER_ULONG(page);
    MmUnmapIoSpace((PVOID)page, PAGE_SIZE);
    DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL,
        "Ferrox PCI %04x:%04x BAR0 verified BOOT0=%08lx chipset=%03lx\n",
        pci.VendorID, pci.DeviceID, boot, (boot >> 20) & 0x1ff);
    return ferrox_boot0_match(boot) ? STATUS_SUCCESS : STATUS_DEVICE_HARDWARE_ERROR;
}
