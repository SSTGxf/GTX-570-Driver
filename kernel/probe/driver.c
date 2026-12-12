// Independent read-only PCI probe; not a WDDM miniport.
#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>
#include <wdmguid.h>
DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD ProbeAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE ProbePrepare;
EVT_WDF_DEVICE_D0_ENTRY ProbeD0;
typedef struct _PROBE_CONTEXT {
    PHYSICAL_ADDRESS RegisterBase;
    BOOLEAN BarVerified;
} PROBE_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(PROBE_CONTEXT, ProbeContext)
NTSTATUS DriverEntry(PDRIVER_OBJECT object, PUNICODE_STRING path) {
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, ProbeAdd);
    return WdfDriverCreate(object, path, WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
NTSTATUS ProbeAdd(WDFDRIVER driver, PWDFDEVICE_INIT init) {
    WDF_PNPPOWER_EVENT_CALLBACKS callbacks;
    WDF_OBJECT_ATTRIBUTES attrs;
    WDFDEVICE device;
    UNREFERENCED_PARAMETER(driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&callbacks);
    callbacks.EvtDevicePrepareHardware = ProbePrepare;
    callbacks.EvtDeviceD0Entry = ProbeD0;
    WdfDeviceInitSetPnpPowerEventCallbacks(init, &callbacks);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attrs, PROBE_CONTEXT);
    return WdfDeviceCreate(&init, &attrs, &device);
}
NTSTATUS ProbePrepare(WDFDEVICE device, WDFCMRESLIST raw, WDFCMRESLIST translated) {
    BUS_INTERFACE_STANDARD bus = {0};
    PCI_COMMON_HEADER pci = {0};
    PROBE_CONTEXT* ctx = ProbeContext(device);
    ULONG count, bytes, matches = 0;
    NTSTATUS status;
    ctx->BarVerified = FALSE;
    status = WdfFdoQueryForInterface(device, &GUID_BUS_INTERFACE_STANDARD,
        (PINTERFACE)&bus, sizeof(bus), 1, NULL);
    if (!NT_SUCCESS(status)) return status;
    bytes = bus.GetBusData(bus.Context, PCI_WHICHSPACE_CONFIG, &pci, 0, sizeof(pci));
    bus.InterfaceDereference(bus.Context);
    if (bytes < sizeof(pci) || pci.VendorID != 0x10de ||
        (pci.DeviceID != 0x1081 && pci.DeviceID != 0x1086) ||
        (pci.HeaderType & 0x7f) != 0 || pci.BaseClass != 3)
        return STATUS_NOT_SUPPORTED;
    // Only accept a 32-bit memory BAR0, matched against raw PCI resources.
    ULONG bar = pci.u.type0.BaseAddresses[0];
    if ((bar & 7) != 0 || (bar & ~0xFUL) == 0) return STATUS_NOT_SUPPORTED;
    count = WdfCmResourceListGetCount(raw);
    if (count != WdfCmResourceListGetCount(translated)) return STATUS_DEVICE_CONFIGURATION_ERROR;
    for (ULONG i = 0; i < count; ++i) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR a = WdfCmResourceListGetDescriptor(raw, i);
        PCM_PARTIAL_RESOURCE_DESCRIPTOR b = WdfCmResourceListGetDescriptor(translated, i);
        if (!a || !b || a->Type != CmResourceTypeMemory || b->Type != CmResourceTypeMemory) continue;
        if (a->u.Memory.Start.QuadPart != (LONGLONG)(bar & ~0xFUL)) continue;
        if (a->u.Memory.Length < PAGE_SIZE || b->u.Memory.Length < PAGE_SIZE) return STATUS_DEVICE_CONFIGURATION_ERROR;
        ctx->RegisterBase = b->u.Memory.Start;
        ++matches;
    }
    if (matches != 1) return STATUS_DEVICE_CONFIGURATION_ERROR;
    ctx->BarVerified = TRUE;
    KdPrintEx((DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
        "GTX570 probe: PCI %04x:%04x BAR0 matched\n", pci.VendorID, pci.DeviceID));
    return STATUS_SUCCESS;
}
NTSTATUS ProbeD0(WDFDEVICE device, WDF_POWER_DEVICE_STATE previous) {
    PROBE_CONTEXT* ctx = ProbeContext(device);
    PVOID page;
    ULONG boot, chipset;
    UNREFERENCED_PARAMETER(previous);
    if (!ctx->BarVerified) return STATUS_DEVICE_CONFIGURATION_ERROR;
    page = MmMapIoSpaceEx(ctx->RegisterBase, PAGE_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    if (!page) return STATUS_INSUFFICIENT_RESOURCES;
    boot = READ_REGISTER_ULONG((volatile ULONG*)page);
    MmUnmapIoSpace(page, PAGE_SIZE);
    chipset = (boot >> 20) & 0x1ff;
    KdPrintEx((DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
        "GTX570 probe: PMC BOOT0=%08lx chipset=%03lx\n", boot, chipset));
    if (boot == 0 || boot == MAXULONG || chipset != 0xc8) return STATUS_DEVICE_HARDWARE_ERROR;
    // Deliberately fail start: do not claim a working display adapter.
    return STATUS_NOT_SUPPORTED;
}
