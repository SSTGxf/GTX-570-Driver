#pragma once
#include "../../include/gtx570/native_gf110.h"

/* Scoped to StartDevice, with adapter mutex held. No retained MMIO mapping.
 * Recheck the PCI power/decode state before every page access. Re-translate
 * the specific page and require agreement with the original BAR assignment.
 * Surprise removal between checks and reads remains a hardware-test risk. */
typedef struct {
    PDEVICE_OBJECT pdo;
    DXGKRNL_INTERFACE *dx;
    const FX_RESOURCES *resources;
    volatile LONG *reset;
} FX_HW_PROBE;
_IRQL_requires_(PASSIVE_LEVEL)
static int ReadNativeRegister(void *context,unsigned reg,unsigned *value)
{
    FX_HW_PROBE *p=(FX_HW_PROBE *)context;
    const FX_RESOURCES *r;
    PCI_COMMON_CONFIG pci={0};
    PHYSICAL_ADDRESS cpu={0};
    volatile ULONG *page;
    ULONG bytes=0,offset=reg&~4095u;
    unsigned observed;
    NTSTATUS status;
    if(!p || !p->reset || !p->resources || !p->dx || !p->pdo || !value || !fx_native_allowed(reg) || (reg&3u) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       InterlockedCompareExchange(p->reset,0,0)) return 0;
    r=p->resources;
    if(!ferrox_boot0_match(r->boot0) || r->barLength<PAGE_SIZE ||
       offset>r->barLength-PAGE_SIZE || offset>0xffffffffu-r->barRaw) return 0;
    status=p->dx->DxgkCbReadDeviceSpace(p->dx->DeviceHandle,DXGK_WHICHSPACE_CONFIG,
        &pci,0,sizeof(pci),&bytes);
    if(status!=STATUS_SUCCESS || bytes!=sizeof(pci) ||
       !ferrox_pci_match(pci.VendorID,pci.DeviceID,pci.BaseClass) ||
       pci.DeviceID!=r->device || pci.RevisionID!=r->revision ||
       pci.u.type0.SubVendorID!=r->subsystemVendor ||
       pci.u.type0.SubSystemID!=r->subsystemDevice || pci.SubClass!=0 || (pci.HeaderType&0x7f) ||
       !(pci.Command&PCI_ENABLE_MEMORY_SPACE) ||
       !(pci.Status&PCI_STATUS_CAPABILITIES_LIST) ||
       pci.u.type0.BaseAddresses[0]!=r->barRaw ||
       !ferrox_d0((const UCHAR *)&pci,bytes,pci.u.type0.CapabilitiesPtr)) return 0;
    if(InterlockedCompareExchange(p->reset,0,0))return 0;
    status=TranslatePage(p->pdo,r->barRaw+offset,&cpu);
    if(status!=STATUS_SUCCESS || (ULONGLONG)cpu.QuadPart!=r->barCpu+offset ||
       InterlockedCompareExchange(p->reset,0,0)) return 0;
    page=MmMapIoSpaceEx(cpu,PAGE_SIZE,PAGE_READONLY|PAGE_NOCACHE);
    if(!page) return 0;
    if(InterlockedCompareExchange(p->reset,0,0)) {
        MmUnmapIoSpace((PVOID)page,PAGE_SIZE);return 0;
    }
    observed=(unsigned)READ_REGISTER_ULONG(page+((reg&4095u)/4u));
    MmUnmapIoSpace((PVOID)page,PAGE_SIZE);
    if(InterlockedCompareExchange(p->reset,0,0) || observed==~0u)return 0;
    *value=observed;
    return 1;
}
static int SampleNativeHpd(void *context,unsigned gpio)
{
    FX_NATIVE_IO *io=(FX_NATIVE_IO *)context;
    return fx_native_gpio(io,gpio);
}
