/* The firmware-timed path is used by firmware-driver.c. The rest is
 * compiled separately from diagnostic SYS. These routines implement real
 * WDDM object inspection and synchronous presentation, but do not establish
 * a physical route, program timings, or authorize any hardware writes.
 * Caller must own the verified adapter lifetime, lock, and mode mappings.
 * See docs/FIXED-DISPLAY.md before integrating. */
#define DXGKDDI_INTERFACE_VERSION 0x300E
#include <ntddk.h>
#include <dispmprt.h>
#include "../../include/gtx570/shadow_display.h"
#include "../../include/gtx570/display_gate.h"
#include "../../include/gtx570/scanout_session.h"

/* Display-only sources and paths use the SCRGB token in WDDM, and the OS may
 * leave it uninitialized. The strict native path keeps its SRGB contract. */
static D3DKMDT_COLOR_BASIS PathBasis(const FX_FIXED_PATH *fixed)
{
    return fixed->firmware?D3DKMDT_CB_SCRGB:D3DKMDT_CB_SRGB;
}
static int BasisMatches(D3DKMDT_COLOR_BASIS basis,const FX_FIXED_PATH *fixed)
{
    return basis==PathBasis(fixed) || (fixed->firmware && basis==D3DKMDT_CB_UNINITIALIZED);
}
static int SourceMatches(const D3DKMDT_VIDPN_SOURCE_MODE *m,const FX_FIXED_PATH *fixed)
{
    const D3DKMDT_GRAPHICS_RENDERING_FORMAT *g;
    FX_LAYOUT l;
    if(m->Type!=D3DKMDT_RMT_GRAPHICS)return 0;
    g=&m->Format.Graphics;
    l.width=g->PrimSurfSize.cx;l.height=g->PrimSurfSize.cy;l.pitch=g->Stride;
    l.format=g->PixelFormat==D3DDDIFMT_X8R8G8B8?FxBgrx:
        g->PixelFormat==D3DDDIFMT_A8R8G8B8?FxBgra:FxUnknownPixel;
    return fx_surface_bytes(l) && l.width==fixed->layout.width &&
        l.height==fixed->layout.height && l.format==fixed->layout.format &&
        g->VisibleRegionSize.cx==l.width && g->VisibleRegionSize.cy==l.height &&
        BasisMatches(g->ColorBasis,fixed) && g->PixelValueAccessMode==D3DKMDT_PVAM_DIRECT;
}
static int TargetMatches(const D3DKMDT_VIDPN_TARGET_MODE *m,const FX_FIXED_PATH *fixed)
{
    const D3DKMDT_VIDEO_SIGNAL_INFO *s=&m->VideoSignalInfo;
    if(fixed->firmware)
        return s->ActiveSize.cx==fixed->layout.width && s->ActiveSize.cy==fixed->layout.height;
    return s->ActiveSize.cx==fixed->layout.width && s->ActiveSize.cy==fixed->layout.height &&
        s->TotalSize.cx==fixed->totalX && s->TotalSize.cy==fixed->totalY &&
        s->PixelRate==fixed->pixelHz && s->ScanLineOrdering==D3DDDI_VSSLO_PROGRESSIVE;
}
static int PathMatches(const D3DKMDT_VIDPN_PRESENT_PATH *p,const FX_FIXED_PATH *fixed,int pinned)
{
    const D3DKMDT_VIDPN_PRESENT_PATH_TRANSFORMATION *t=&p->ContentTransformation;
    if(p->VidPnSourceId!=0 || p->VidPnTargetId!=fixed->target)return 0;
    if(fixed->firmware) {
        /* Source and target are the same size, so centered is identity. */
        return (t->Scaling==D3DKMDT_VPPS_IDENTITY || t->Scaling==D3DKMDT_VPPS_CENTERED ||
                t->Scaling==D3DKMDT_VPPS_NOTSPECIFIED || t->Scaling==D3DKMDT_VPPS_UNINITIALIZED ||
                (!pinned && t->Scaling==D3DKMDT_VPPS_UNPINNED)) &&
            (t->Rotation==D3DKMDT_VPPR_IDENTITY || t->Rotation==D3DKMDT_VPPR_NOTSPECIFIED ||
                t->Rotation==D3DKMDT_VPPR_UNINITIALIZED ||
                (!pinned && t->Rotation==D3DKMDT_VPPR_UNPINNED)) &&
            (!pinned || (BasisMatches(p->VidPnTargetColorBasis,fixed) &&
                p->GammaRamp.Type==D3DDDI_GAMMARAMP_DEFAULT));
    }
    return (t->Scaling==D3DKMDT_VPPS_IDENTITY ||
            (!pinned && t->Scaling==D3DKMDT_VPPS_UNPINNED)) &&
        (t->Rotation==D3DKMDT_VPPR_IDENTITY ||
            (!pinned && t->Rotation==D3DKMDT_VPPR_UNPINNED)) &&
        !p->VisibleFromActiveTLOffset.cx && !p->VisibleFromActiveTLOffset.cy &&
        !p->VisibleFromActiveBROffset.cx && !p->VisibleFromActiveBROffset.cy &&
        p->VidPnTargetColorBasis==D3DKMDT_CB_SRGB &&
        p->CopyProtection.CopyProtectionType==D3DKMDT_VPPMT_NOPROTECTION &&
        p->GammaRamp.Type==D3DDDI_GAMMARAMP_DEFAULT;
}

static NTSTATUS CheckSource(D3DKMDT_HVIDPN h,const DXGK_VIDPN_INTERFACE *v,
    const FX_FIXED_PATH *fixed,int pinned,int *hasPinned)
{
    D3DKMDT_HVIDPNSOURCEMODESET set=0;
    const DXGK_VIDPNSOURCEMODESET_INTERFACE *ops=NULL;
    const D3DKMDT_VIDPN_SOURCE_MODE *m=NULL;
    NTSTATUS st,release;
    if(hasPinned)*hasPinned=0;
    st=v->pfnAcquireSourceModeSet(h,0,&set,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnAcquirePinnedModeInfo || !ops->pfnReleaseModeInfo)
        st=STATUS_INVALID_DEVICE_STATE;
    else {
        st=ops->pfnAcquirePinnedModeInfo(set,&m);
        if(NT_SUCCESS(st)) {
            if(hasPinned)*hasPinned=m!=NULL;
            st=(m?SourceMatches(m,fixed):!pinned)?STATUS_SUCCESS:STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
            if(m) {
                release=ops->pfnReleaseModeInfo(set,m);
                if(!NT_SUCCESS(release))st=release;
            }
        }
    }
    release=v->pfnReleaseSourceModeSet(h,set);
    return !NT_SUCCESS(release)?release:st;
}
static NTSTATUS CheckTarget(D3DKMDT_HVIDPN h,const DXGK_VIDPN_INTERFACE *v,
    const FX_FIXED_PATH *fixed,int pinned,int *hasPinned)
{
    D3DKMDT_HVIDPNTARGETMODESET set=0;
    const DXGK_VIDPNTARGETMODESET_INTERFACE *ops=NULL;
    const D3DKMDT_VIDPN_TARGET_MODE *m=NULL;
    NTSTATUS st,release;
    if(hasPinned)*hasPinned=0;
    st=v->pfnAcquireTargetModeSet(h,fixed->target,&set,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnAcquirePinnedModeInfo || !ops->pfnReleaseModeInfo)
        st=STATUS_INVALID_DEVICE_STATE;
    else {
        st=ops->pfnAcquirePinnedModeInfo(set,&m);
        if(NT_SUCCESS(st)) {
            if(hasPinned)*hasPinned=m!=NULL;
            st=(m?TargetMatches(m,fixed):!pinned)?STATUS_SUCCESS:STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
            if(m) {
                release=ops->pfnReleaseModeInfo(set,m);
                if(!NT_SUCCESS(release))st=release;
            }
        }
    }
    release=v->pfnReleaseTargetModeSet(h,set);
    return !NT_SUCCESS(release)?release:st;
}

/* Read an actual OS-owned VidPN, release every acquired object and return
 * an ordinary Ferrox path only after successful matching. Null/empty VidPN
 * yields zero paths. Pinned required for a future commit callback. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxInspectQualifiedVidPn(DXGKCB_QUERYVIDPNINTERFACE query,
    D3DKMDT_HVIDPN h,const FX_FIXED_PATH *fixed,int pinned,
    FX_PATH_REQUEST *out,unsigned *count)
{
    const DXGK_VIDPN_INTERFACE *v=NULL;
    D3DKMDT_HVIDPNTOPOLOGY top=0;
    const DXGK_VIDPNTOPOLOGY_INTERFACE *ops=NULL;
    const D3DKMDT_VIDPN_PRESENT_PATH *p=NULL;
    SIZE_T n=0;
    NTSTATUS st,release;
    FX_PATH_REQUEST r={0};
    if(!out || !count || KeGetCurrentIrql()!=PASSIVE_LEVEL)return STATUS_INVALID_PARAMETER;
    *count=0;RtlZeroMemory(out,sizeof(*out));
    if(!h)return STATUS_SUCCESS;
    if(!query)return STATUS_INVALID_DEVICE_STATE;
    st=query(h,DXGK_VIDPN_INTERFACE_VERSION_V1,&v);
    if(!NT_SUCCESS(st))return st;
    if(!v || !v->pfnGetTopology)return STATUS_INVALID_DEVICE_STATE;
    st=v->pfnGetTopology(h,&top,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnGetNumPaths)return STATUS_INVALID_DEVICE_STATE;
    st=ops->pfnGetNumPaths(top,&n);
    if(!NT_SUCCESS(st) || !n)return st;
    if(n!=1 || !fx_fixed_timing_valid(fixed))
        return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    if(!ops->pfnAcquireFirstPathInfo || !ops->pfnReleasePathInfo ||
       !v->pfnAcquireSourceModeSet || !v->pfnReleaseSourceModeSet ||
       !v->pfnAcquireTargetModeSet || !v->pfnReleaseTargetModeSet)
        return STATUS_INVALID_DEVICE_STATE;
    st=ops->pfnAcquireFirstPathInfo(top,&p);
    if(!NT_SUCCESS(st))return st;
    if(!p)return STATUS_INVALID_DEVICE_STATE;
    st=PathMatches(p,fixed,pinned)?STATUS_SUCCESS:STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    release=ops->pfnReleasePathInfo(top,p);
    if(!NT_SUCCESS(release))return release;
    if(!NT_SUCCESS(st))return st;
    st=CheckSource(h,v,fixed,pinned,NULL);
    if(!NT_SUCCESS(st))return st;
    st=CheckTarget(h,v,fixed,pinned,NULL);
    if(!NT_SUCCESS(st))return st;
    r.source=0;r.target=fixed->target;r.width=fixed->layout.width;
    r.height=fixed->layout.height;r.pitch=fixed->layout.pitch;r.format=fixed->layout.format;
    r.identityScaling=r.identityRotation=r.defaultGamma=r.noProtection=1;
    *out=r;*count=1;return STATUS_SUCCESS;
}

/* Real timing is unknown and is reported that way, never invented. */
VOID FerroxFirmwareSignal(D3DKMDT_VIDEO_SIGNAL_INFO *s,const FX_FIXED_PATH *fixed)
{
    RtlZeroMemory(s,sizeof(*s));
    s->VideoStandard=D3DKMDT_VSS_OTHER;
    s->ActiveSize.cx=s->TotalSize.cx=fixed->layout.width;
    s->ActiveSize.cy=s->TotalSize.cy=fixed->layout.height;
    s->VSyncFreq.Numerator=s->VSyncFreq.Denominator=D3DKMDT_FREQUENCY_NOTSPECIFIED;
    s->HSyncFreq.Numerator=s->HSyncFreq.Denominator=D3DKMDT_FREQUENCY_NOTSPECIFIED;
    s->PixelRate=D3DKMDT_FREQUENCY_NOTSPECIFIED;
    s->ScanLineOrdering=D3DDDI_VSSLO_PROGRESSIVE;
}

/* Populate and assign one unpinned, non-pivot mode set. The future
 * cofunctional callback must establish the topology and select which set
 * may be replaced. Successful AddMode/AssignModeSet transfers ownership.
 * These functions remain outside the diagnostic SYS. */
_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS AssignFixedSource(D3DKMDT_HVIDPN h,const DXGK_VIDPN_INTERFACE *v,
    const FX_FIXED_PATH *fixed,int pin)
{
    D3DKMDT_HVIDPNSOURCEMODESET set=0;
    const DXGK_VIDPNSOURCEMODESET_INTERFACE *ops=NULL;
    D3DKMDT_VIDPN_SOURCE_MODE *m=NULL;
    D3DKMDT_GRAPHICS_RENDERING_FORMAT *g;
    NTSTATUS st,release;
    UINT modeId;
    if(!h || !v || !fx_fixed_timing_valid(fixed) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL || !v->pfnCreateNewSourceModeSet ||
       !v->pfnAssignSourceModeSet || !v->pfnReleaseSourceModeSet)
        return STATUS_INVALID_PARAMETER;
    st=v->pfnCreateNewSourceModeSet(h,0,&set,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnCreateNewModeInfo || !ops->pfnAddMode ||
       !ops->pfnReleaseModeInfo || (pin && !ops->pfnPinMode)){st=STATUS_INVALID_DEVICE_STATE;goto done;}
    st=ops->pfnCreateNewModeInfo(set,&m);
    if(!NT_SUCCESS(st))goto done;
    if(!m){st=STATUS_INVALID_DEVICE_STATE;goto done;}
    m->Type=D3DKMDT_RMT_GRAPHICS;
    g=&m->Format.Graphics;
    RtlZeroMemory(g,sizeof(*g));
    g->PrimSurfSize.cx=g->VisibleRegionSize.cx=fixed->layout.width;
    g->PrimSurfSize.cy=g->VisibleRegionSize.cy=fixed->layout.height;
    g->Stride=fixed->layout.pitch;
    g->PixelFormat=fixed->layout.format==FxBgra?D3DDDIFMT_A8R8G8B8:D3DDDIFMT_X8R8G8B8;
    g->ColorBasis=PathBasis(fixed);
    g->PixelValueAccessMode=D3DKMDT_PVAM_DIRECT;
    modeId=m->Id;
    st=ops->pfnAddMode(set,m);
    if(!NT_SUCCESS(st)){
        release=ops->pfnReleaseModeInfo(set,m);
        if(!NT_SUCCESS(release))st=release;
        goto done;
    }
    if(pin) {
        st=ops->pfnPinMode(set,modeId);
        if(!NT_SUCCESS(st))goto done;
    }
    st=v->pfnAssignSourceModeSet(h,0,set);
    /* The OS consumes the set after validating the arguments, even on
       a pinned-mode conflict. Release only on invalid input status. */
    if(st!=STATUS_GRAPHICS_INVALID_VIDPN &&
       st!=STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_SOURCE &&
       st!=STATUS_GRAPHICS_INVALID_VIDPN_SOURCEMODESET)return st;
done:
    release=v->pfnReleaseSourceModeSet(h,set);
    return !NT_SUCCESS(release)?release:st;
}

_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS AssignFixedTarget(D3DKMDT_HVIDPN h,const DXGK_VIDPN_INTERFACE *v,
    const FX_FIXED_PATH *fixed,int pin)
{
    D3DKMDT_HVIDPNTARGETMODESET set=0;
    const DXGK_VIDPNTARGETMODESET_INTERFACE *ops=NULL;
    D3DKMDT_VIDPN_TARGET_MODE *m=NULL;
    D3DKMDT_VIDEO_SIGNAL_INFO *s;
    NTSTATUS st,release;
    UINT modeId;
    if(!h || !v || !fx_fixed_timing_valid(fixed) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL || !v->pfnCreateNewTargetModeSet ||
       !v->pfnAssignTargetModeSet || !v->pfnReleaseTargetModeSet)
        return STATUS_INVALID_PARAMETER;
    st=v->pfnCreateNewTargetModeSet(h,fixed->target,&set,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnCreateNewModeInfo || !ops->pfnAddMode ||
       !ops->pfnReleaseModeInfo || (pin && !ops->pfnPinMode)){st=STATUS_INVALID_DEVICE_STATE;goto done;}
    st=ops->pfnCreateNewModeInfo(set,&m);
    if(!NT_SUCCESS(st))goto done;
    if(!m){st=STATUS_INVALID_DEVICE_STATE;goto done;}
    s=&m->VideoSignalInfo;
    RtlZeroMemory(s,sizeof(*s));
    s->VideoStandard=D3DKMDT_VSS_OTHER;
    s->ActiveSize.cx=fixed->layout.width;s->ActiveSize.cy=fixed->layout.height;
    s->TotalSize.cx=fixed->totalX;s->TotalSize.cy=fixed->totalY;
    s->PixelRate=fixed->pixelHz;
    s->HSyncFreq.Numerator=fixed->pixelHz;s->HSyncFreq.Denominator=fixed->totalX;
    s->VSyncFreq.Numerator=fixed->pixelHz;s->VSyncFreq.Denominator=fixed->totalX*fixed->totalY;
    s->ScanLineOrdering=D3DDDI_VSSLO_PROGRESSIVE;
    m->Preference=D3DKMDT_MP_NOTPREFERRED;
    if(fixed->firmware) {
        FerroxFirmwareSignal(s,fixed);
        m->Preference=D3DKMDT_MP_PREFERRED;
    }
    modeId=m->Id;
    st=ops->pfnAddMode(set,m);
    if(!NT_SUCCESS(st)){
        release=ops->pfnReleaseModeInfo(set,m);
        if(!NT_SUCCESS(release))st=release;
        goto done;
    }
    if(pin) {
        st=ops->pfnPinMode(set,modeId);
        if(!NT_SUCCESS(st))goto done;
    }
    st=v->pfnAssignTargetModeSet(h,fixed->target,set);
    /* The OS consumes the set after validating the arguments, even on
       a pinned-mode conflict. Release only on invalid input status. */
    if(st!=STATUS_GRAPHICS_INVALID_VIDPN &&
       st!=STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_TARGET &&
       st!=STATUS_GRAPHICS_INVALID_VIDPN_TARGETMODESET)return st;
done:
    release=v->pfnReleaseTargetModeSet(h,set);
    return !NT_SUCCESS(release)?release:st;
}

/* Construct a single qualified functional topology, including pinned modes.
 * Only an empty OS-owned recommendation object is accepted. The caller
 * must establish a verified route and timing and supply the correct target.
 * The OS owns any partial edits if the recommendation is rejected. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxRecommendFixedVidPn(DXGKCB_QUERYVIDPNINTERFACE query,
    D3DKMDT_HVIDPN h,const FX_FIXED_PATH *fixed)
{
    const DXGK_VIDPN_INTERFACE *v=NULL;
    const DXGK_VIDPNTOPOLOGY_INTERFACE *ops=NULL;
    D3DKMDT_HVIDPNTOPOLOGY top=0;
    D3DKMDT_VIDPN_PRESENT_PATH *path=NULL;
    FX_PATH_REQUEST result={0};
    SIZE_T n=0;
    unsigned count=0;
    NTSTATUS st;
    if(!query || !h || !fx_fixed_timing_valid(fixed) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL)return STATUS_INVALID_PARAMETER;
    st=query(h,DXGK_VIDPN_INTERFACE_VERSION_V1,&v);
    if(!NT_SUCCESS(st))return st;
    if(!v || !v->pfnGetTopology)return STATUS_INVALID_DEVICE_STATE;
    st=v->pfnGetTopology(h,&top,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnGetNumPaths || !ops->pfnCreateNewPathInfo ||
       !ops->pfnAddPath)return STATUS_INVALID_DEVICE_STATE;
    st=ops->pfnGetNumPaths(top,&n);
    if(!NT_SUCCESS(st))return st;
    if(n)return STATUS_GRAPHICS_NO_RECOMMENDED_FUNCTIONAL_VIDPN;
    st=ops->pfnCreateNewPathInfo(top,&path);
    if(!NT_SUCCESS(st))return st;
    if(!path)return STATUS_INVALID_DEVICE_STATE;
    RtlZeroMemory(path,sizeof(*path));
    path->VidPnSourceId=0;path->VidPnTargetId=fixed->target;
    path->ImportanceOrdinal=D3DKMDT_VPPI_PRIMARY;
    path->ContentTransformation.Scaling=D3DKMDT_VPPS_IDENTITY;
    path->ContentTransformation.Rotation=D3DKMDT_VPPR_IDENTITY;
    path->ContentTransformation.ScalingSupport.Identity=1;
    path->ContentTransformation.RotationSupport.Identity=1;
    path->VidPnTargetColorBasis=D3DKMDT_CB_SRGB;
    path->VidPnTargetColorCoeffDynamicRanges.FirstChannel=8;
    path->VidPnTargetColorCoeffDynamicRanges.SecondChannel=8;
    path->VidPnTargetColorCoeffDynamicRanges.ThirdChannel=8;
    path->Content=D3DKMDT_VPPC_GRAPHICS;
    path->CopyProtection.CopyProtectionType=D3DKMDT_VPPMT_NOPROTECTION;
    path->GammaRamp.Type=D3DDDI_GAMMARAMP_DEFAULT;
    /* The VidPN manager owns the path after AddPath is called. Do not
       release it again on failure; see the WDK ReleasePathInfo contract. */
    st=ops->pfnAddPath(top,path);
    if(!NT_SUCCESS(st))return st;
    st=AssignFixedSource(h,v,fixed,1);
    if(!NT_SUCCESS(st))return st;
    st=AssignFixedTarget(h,v,fixed,1);
    if(!NT_SUCCESS(st))return st;
    st=FerroxInspectQualifiedVidPn(query,h,fixed,1,&result,&count);
    if(!NT_SUCCESS(st))return st;
    return count==1?STATUS_SUCCESS:STATUS_GRAPHICS_NO_RECOMMENDED_FUNCTIONAL_VIDPN;
}

/* Single-path cofunctional enumeration candidate. The caller supplies a
 * qualified fixed route and a passive-level snapshot; never called from
 * diagnostic DDI registration. Pivots and pinned modes are preserved.
 * On a later failure, earlier OS-owned edits belong to the rejected VidPN. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxEnumerateFixedModes(DXGKCB_QUERYVIDPNINTERFACE query,
    const DXGKARG_ENUMVIDPNCOFUNCMODALITY *args,const FX_FIXED_PATH *fixed)
{
    const DXGK_VIDPN_INTERFACE *v=NULL;
    const DXGK_VIDPNTOPOLOGY_INTERFACE *ops=NULL;
    const D3DKMDT_VIDPN_PRESENT_PATH *p=NULL;
    D3DKMDT_VIDPN_PRESENT_PATH path={0};
    D3DKMDT_HVIDPN h;
    D3DKMDT_HVIDPNTOPOLOGY top=0;
    SIZE_T n=0;
    NTSTATUS st,release;
    int sourcePinned=0,targetPinned=0,sourcePivot=0,targetPivot=0;
    int scalingPivot=0,rotationPivot=0,update=0;
    if(!query || !args || !args->hConstrainingVidPn ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL)return STATUS_INVALID_PARAMETER;
    h=args->hConstrainingVidPn;
    st=query(h,DXGK_VIDPN_INTERFACE_VERSION_V1,&v);
    if(!NT_SUCCESS(st))return st;
    if(!v || !v->pfnGetTopology)return STATUS_INVALID_DEVICE_STATE;
    st=v->pfnGetTopology(h,&top,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnGetNumPaths)return STATUS_INVALID_DEVICE_STATE;
    st=ops->pfnGetNumPaths(top,&n);
    if(!NT_SUCCESS(st) || !n)return st;
    if(n!=1 || !fx_fixed_timing_valid(fixed))
        return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    if(!ops->pfnAcquireFirstPathInfo || !ops->pfnReleasePathInfo ||
       !v->pfnAcquireSourceModeSet || !v->pfnReleaseSourceModeSet ||
       !v->pfnAcquireTargetModeSet || !v->pfnReleaseTargetModeSet)
        return STATUS_INVALID_DEVICE_STATE;
    switch(args->EnumPivotType) {
    case D3DKMDT_EPT_NOPIVOT:break;
    case D3DKMDT_EPT_VIDPNSOURCE:
        if(args->EnumPivot.VidPnSourceId!=0)return STATUS_INVALID_PARAMETER;
        sourcePivot=1;break;
    case D3DKMDT_EPT_VIDPNTARGET:
        if(args->EnumPivot.VidPnTargetId!=fixed->target)return STATUS_INVALID_PARAMETER;
        targetPivot=1;break;
    case D3DKMDT_EPT_SCALING:
    case D3DKMDT_EPT_ROTATION:
        if(args->EnumPivot.VidPnSourceId!=0 || args->EnumPivot.VidPnTargetId!=fixed->target)
            return STATUS_INVALID_PARAMETER;
        scalingPivot=args->EnumPivotType==D3DKMDT_EPT_SCALING;
        rotationPivot=args->EnumPivotType==D3DKMDT_EPT_ROTATION;break;
    default:return STATUS_INVALID_PARAMETER;
    }
    st=ops->pfnAcquireFirstPathInfo(top,&p);
    if(!NT_SUCCESS(st))return st;
    if(!p)return STATUS_INVALID_DEVICE_STATE;
    path=*p;
    release=ops->pfnReleasePathInfo(top,p);
    if(!NT_SUCCESS(release))return release;
    if(!PathMatches(&path,fixed,0))return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    st=CheckSource(h,v,fixed,0,&sourcePinned);
    if(!NT_SUCCESS(st))return st;
    st=CheckTarget(h,v,fixed,0,&targetPinned);
    if(!NT_SUCCESS(st))return st;
    if(!scalingPivot && path.ContentTransformation.Scaling==D3DKMDT_VPPS_UNPINNED) {
        RtlZeroMemory(&path.ContentTransformation.ScalingSupport,
            sizeof(path.ContentTransformation.ScalingSupport));
        path.ContentTransformation.ScalingSupport.Identity=1;
        if(fixed->firmware)path.ContentTransformation.ScalingSupport.Centered=1;
        update=1;
    }
    if(!rotationPivot && path.ContentTransformation.Rotation==D3DKMDT_VPPR_UNPINNED) {
        RtlZeroMemory(&path.ContentTransformation.RotationSupport,
            sizeof(path.ContentTransformation.RotationSupport));
        path.ContentTransformation.RotationSupport.Identity=1;update=1;
    }
    if(update && !ops->pfnUpdatePathSupportInfo)return STATUS_INVALID_DEVICE_STATE;
    if(!sourcePinned && !sourcePivot) {
        st=AssignFixedSource(h,v,fixed,0);
        if(!NT_SUCCESS(st))return st;
    }
    if(!targetPinned && !targetPivot) {
        st=AssignFixedTarget(h,v,fixed,0);
        if(!NT_SUCCESS(st))return st;
    }
    return update?ops->pfnUpdatePathSupportInfo(top,&path):STATUS_SUCCESS;
}

/* Topology shape only. Pinned details are checked when modes are enumerated
 * and again on commit, so an intermediate VidPN is not refused early. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxCountPaths(DXGKCB_QUERYVIDPNINTERFACE query,D3DKMDT_HVIDPN h,SIZE_T *count)
{
    const DXGK_VIDPN_INTERFACE *v=NULL;
    const DXGK_VIDPNTOPOLOGY_INTERFACE *ops=NULL;
    D3DKMDT_HVIDPNTOPOLOGY top=0;
    NTSTATUS st;
    if(!query || !h || !count || KeGetCurrentIrql()!=PASSIVE_LEVEL)return STATUS_INVALID_PARAMETER;
    *count=0;
    st=query(h,DXGK_VIDPN_INTERFACE_VERSION_V1,&v);
    if(!NT_SUCCESS(st))return st;
    if(!v || !v->pfnGetTopology)return STATUS_INVALID_DEVICE_STATE;
    st=v->pfnGetTopology(h,&top,&ops);
    if(!NT_SUCCESS(st))return st;
    if(!ops || !ops->pfnGetNumPaths)return STATUS_INVALID_DEVICE_STATE;
    return ops->pfnGetNumPaths(top,count);
}

/* Decide whether a functional VidPN lights the firmware path. No path or no
 * pinned source is a valid request to turn it off. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxInspectCommit(DXGKCB_QUERYVIDPNINTERFACE query,D3DKMDT_HVIDPN h,
    const FX_FIXED_PATH *fixed,int *active)
{
    const DXGK_VIDPN_INTERFACE *v=NULL;
    FX_PATH_REQUEST path={0};
    SIZE_T n=0;
    unsigned count=0;
    int pinned=0;
    NTSTATUS st;
    if(!active || !fx_fixed_timing_valid(fixed))return STATUS_INVALID_PARAMETER;
    *active=0;
    st=FerroxCountPaths(query,h,&n);
    if(!NT_SUCCESS(st) || !n)return st;
    st=query(h,DXGK_VIDPN_INTERFACE_VERSION_V1,&v);
    if(!NT_SUCCESS(st))return st;
    if(!v || !v->pfnAcquireSourceModeSet || !v->pfnReleaseSourceModeSet)
        return STATUS_INVALID_DEVICE_STATE;
    st=CheckSource(h,v,fixed,0,&pinned);
    if(!NT_SUCCESS(st) || !pinned)return st;
    st=FerroxInspectQualifiedVidPn(query,h,fixed,1,&path,&count);
    if(!NT_SUCCESS(st))return st;
    *active=fx_path_supported(fixed,&path,count) && count==1;
    return *active?STATUS_SUCCESS:STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
}

/* Candidate commit/visibility bridge, deliberately detached from live
 * DDIs. It changes software session metadata only. The future adapter
 * owner must serialize with present/reset and hold all hardware gates. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxCommitFixedSession(DXGKCB_QUERYVIDPNINTERFACE query,
    D3DKMDT_HVIDPN h,FX_SHADOW_DISPLAY *shadow,unsigned verified,volatile LONG *reset)
{
    FX_PATH_REQUEST path={0};
    unsigned n=0;
    NTSTATUS st;
    if(!shadow || !reset || KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       !fx_display_ready(verified,InterlockedCompareExchange(reset,0,0)))
        return STATUS_DEVICE_NOT_READY;
    st=FerroxInspectQualifiedVidPn(query,h,&shadow->session.path,1,&path,&n);
    if(!NT_SUCCESS(st))return st;
    if(InterlockedCompareExchange(reset,0,0)) {
        fx_shadow_quarantine(shadow);return STATUS_DEVICE_NOT_READY;
    }
    if(!fx_shadow_commit(shadow,&path,n))return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    if(InterlockedCompareExchange(reset,0,0)) {
        fx_shadow_quarantine(shadow);return STATUS_DEVICE_NOT_READY;
    }
    return STATUS_SUCCESS;
}

static void *MapWritePost(unsigned long long address,unsigned bytes)
{
    PHYSICAL_ADDRESS pa;
    pa.QuadPart=(LONGLONG)address;
    return MmMapIoSpaceEx(pa,bytes,PAGE_READWRITE|PAGE_NOCACHE);
}
static void UnmapWritePost(void *p,unsigned bytes){MmUnmapIoSpace(p,bytes);}

/* Not called from the active driver. Require independently verified route,
 * timing and lab approval as well as identity/POST. Caller must have released
 * the original read-only mapping and established linear scanout/cache policy. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxMapQualifiedPost(FX_FRAME *frame,const FX_POST *post,
    const FERROX_RANGE *ranges,unsigned count,unsigned verified,volatile LONG *reset)
{
    const unsigned required=FxGateIdentity|FxGatePost|FxGateRoute|FxGateTiming|FxGateLab;
    if(!reset || (verified&required)!=required || InterlockedCompareExchange(reset,0,0) ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL)return STATUS_DEVICE_NOT_READY;
    if(!fx_frame_attach(frame,post,ranges,count,MapWritePost,UnmapWritePost))
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    if(InterlockedCompareExchange(reset,0,0)) {
        fx_frame_detach(frame);return STATUS_DEVICE_NOT_READY;
    }
    frame->writable=1;return STATUS_SUCCESS;
}

static FX_RECT CaptureRect(const RECT *r)
{
    FX_RECT a;
    a.left=r->left;a.top=r->top;a.right=r->right;a.bottom=r->bottom;
    return a;
}

/* Real WDK source pinning and rectangle capture, followed by synchronous
 * CPU shadow present and a full visible-row flush to the qualified mapping.
 * A whole-frame flush is a correctness-first fallback, not optimized.
 * All ownership and lifetime gates must be established outside this routine.
 * If reset arrives mid-flush, partial output is possible: quarantine the
 * session and require full reinitialization. Never return STATUS_PENDING. */
_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxPresentQualified(FX_SHADOW_DISPLAY *shadow,FX_FRAME *frame,
    const DXGKARG_PRESENT_DISPLAYONLY *args,unsigned verified,volatile LONG *reset)
{
    FX_LAYOUT layout;
    FX_MOVE *moves=NULL;
    FX_RECT *dirty=NULL;
    PMDL mdl=NULL;
    PVOID src=NULL;
    BOOLEAN locked=FALSE;
    NTSTATUS st=STATUS_INVALID_PARAMETER;
    unsigned bytes,i;
    if(!shadow || !frame || !args || !reset ||
       KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       !fx_display_ready(verified,InterlockedCompareExchange(reset,0,0)) ||
       !shadow->session.committed || !shadow->session.visible || shadow->session.quarantined ||
       !frame->owned || !frame->writable || !frame->committed || !frame->visible ||
       !frame->pixels || !shadow->shadow.pixels ||
       ((ULONG_PTR)frame->pixels&3u) || ((ULONG_PTR)shadow->shadow.pixels&3u) ||
       frame->pixels==shadow->shadow.pixels)return STATUS_DEVICE_NOT_READY;
    layout=shadow->shadow.post.layout;
    bytes=fx_surface_bytes(layout);
    if(!bytes || frame->bytes!=bytes || shadow->shadow.bytes!=bytes ||
       frame->post.layout.width!=layout.width || frame->post.layout.height!=layout.height ||
       frame->post.layout.pitch!=layout.pitch || frame->post.layout.format!=layout.format ||
       args->VidPnSourceId!=0 || args->BytesPerPixel!=4 || !args->pSource ||
       args->Pitch<=0 || args->Flags.Value || args->NumMoves>FX_PRESENT_RECT_LIMIT ||
       args->NumDirtyRects>FX_PRESENT_RECT_LIMIT ||
       (args->NumMoves && !args->pMoves) || (args->NumDirtyRects && !args->pDirtyRect))return st;
    layout.pitch=(unsigned)args->Pitch;
    bytes=fx_surface_bytes(layout);
    if(!bytes || (ULONG_PTR)args->pSource>MAXULONG_PTR-(bytes-1u))return st;
    if(args->NumMoves) {
        moves=ExAllocatePool2(POOL_FLAG_NON_PAGED,(SIZE_T)args->NumMoves*sizeof(*moves),'mxeF');
        if(!moves){st=STATUS_INSUFFICIENT_RESOURCES;goto done;}
    }
    if(args->NumDirtyRects) {
        dirty=ExAllocatePool2(POOL_FLAG_NON_PAGED,(SIZE_T)args->NumDirtyRects*sizeof(*dirty),'dxeF');
        if(!dirty){st=STATUS_INSUFFICIENT_RESOURCES;goto done;}
    }
    mdl=IoAllocateMdl(args->pSource,bytes,FALSE,FALSE,NULL);
    if(!mdl){st=STATUS_INSUFFICIENT_RESOURCES;goto done;}
    __try {
        for(i=0;i<args->NumMoves;++i) {
            moves[i].x=args->pMoves[i].SourcePoint.x;
            moves[i].y=args->pMoves[i].SourcePoint.y;
            moves[i].dst=CaptureRect(&args->pMoves[i].DestRect);
        }
        for(i=0;i<args->NumDirtyRects;++i)dirty[i]=CaptureRect(&args->pDirtyRect[i]);
        /* Dxgkrnl supplies the source pointer in this synchronous callback. */
        MmProbeAndLockPages(mdl,KernelMode,IoReadAccess);
        locked=TRUE;
    } __except(EXCEPTION_EXECUTE_HANDLER) {st=GetExceptionCode();goto done;}
    src=MmGetSystemAddressForMdlSafe(mdl,NormalPagePriority|MdlMappingNoWrite|MdlMappingNoExecute);
    if(!src){st=STATUS_INSUFFICIENT_RESOURCES;goto done;}
    if(InterlockedCompareExchange(reset,0,0)){st=STATUS_DEVICE_NOT_READY;goto quarantine;}
    if(!fx_shadow_present(shadow,(const unsigned char *)src,bytes,layout,
        moves,args->NumMoves,dirty,args->NumDirtyRects))goto done;
    layout=frame->post.layout;
    for(i=0;i<layout.height;++i) {
        if(InterlockedCompareExchange(reset,0,0)){st=STATUS_DEVICE_NOT_READY;goto quarantine;}
        WRITE_REGISTER_BUFFER_ULONG((volatile ULONG *)(frame->pixels+i*layout.pitch),
            (PULONG)(shadow->shadow.pixels+i*layout.pitch),layout.width);
    }
    if(InterlockedCompareExchange(reset,0,0)){st=STATUS_DEVICE_NOT_READY;goto quarantine;}
    st=STATUS_SUCCESS;goto done;
quarantine:
    fx_shadow_quarantine(shadow);
    frame->committed=frame->visible=0;
done:
    if(locked)MmUnlockPages(mdl);
    if(mdl)IoFreeMdl(mdl);
    if(moves)ExFreePoolWithTag(moves,'mxeF');
    if(dirty)ExFreePoolWithTag(dirty,'dxeF');
    return st;
}

/* Native session owner candidate. All operations require a caller-held
 * passive-level adapter mutex; reset can latch independently, so physical
 * removal/quiescence must still be implemented by the future adapter owner.
 * This translation unit is not linked into the diagnostic binary. */
typedef struct {
    FX_SCANOUT_SESSION session;
    unsigned char *storage;
} FX_NATIVE_SCANOUT;

_IRQL_requires_(PASSIVE_LEVEL)
VOID FerroxCloseScanout(FX_NATIVE_SCANOUT *owner)
{
    if(!owner || KeGetCurrentIrql()!=PASSIVE_LEVEL)return;
    fx_scanout_close(&owner->session);
    if(owner->storage)ExFreePoolWithTag(owner->storage,'sxeF');
    owner->storage=NULL;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxOpenScanout(FX_NATIVE_SCANOUT *owner,const FX_FIXED_PATH *fixed,
    const FX_POST *post,const FERROX_RANGE *ranges,unsigned count,
    unsigned verified,volatile LONG *reset)
{
    unsigned bytes;
    NTSTATUS st;
    if(!owner || !reset || !fixed || !post || owner->storage ||
       owner->session.frame.owned || KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       !fx_display_ready(verified,InterlockedCompareExchange(reset,0,0)) ||
       !fx_scanout_layout_matches(fixed,post))return STATUS_DEVICE_NOT_READY;
    bytes=fx_surface_bytes(fixed->layout);
    if(!bytes)return STATUS_INVALID_PARAMETER;
    owner->storage=ExAllocatePool2(POOL_FLAG_NON_PAGED,bytes,'sxeF');
    if(!owner->storage)return STATUS_INSUFFICIENT_RESOURCES;
    st=FerroxMapQualifiedPost(&owner->session.frame,post,ranges,count,verified,reset);
    if(!NT_SUCCESS(st))goto fail;
    if(!fx_scanout_open(&owner->session,fixed,owner->storage,bytes) ||
       InterlockedCompareExchange(reset,0,0)) {
        st=STATUS_DEVICE_NOT_READY;goto fail;
    }
    return STATUS_SUCCESS;
fail:
    FerroxCloseScanout(owner);return st;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxCommitScanout(FX_NATIVE_SCANOUT *owner,DXGKCB_QUERYVIDPNINTERFACE query,
    D3DKMDT_HVIDPN h,unsigned verified,volatile LONG *reset)
{
    FX_PATH_REQUEST path={0};
    unsigned n=0;
    NTSTATUS st;
    if(!owner || !reset || KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       !fx_display_ready(verified,InterlockedCompareExchange(reset,0,0)) ||
       !owner->session.frame.owned)return STATUS_DEVICE_NOT_READY;
    st=FerroxInspectQualifiedVidPn(query,h,&owner->session.shadow.session.path,1,&path,&n);
    if(!NT_SUCCESS(st))return st;
    if(InterlockedCompareExchange(reset,0,0))goto quarantine;
    if(!fx_scanout_commit(&owner->session,&path,n))return STATUS_GRAPHICS_VIDPN_MODALITY_NOT_SUPPORTED;
    if(!InterlockedCompareExchange(reset,0,0))return STATUS_SUCCESS;
quarantine:
    fx_scanout_quarantine(&owner->session);return STATUS_DEVICE_NOT_READY;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxSetScanoutVisibility(FX_NATIVE_SCANOUT *owner,unsigned source,
    int visible,unsigned verified,volatile LONG *reset)
{
    if(!owner || !reset || KeGetCurrentIrql()!=PASSIVE_LEVEL ||
       !fx_display_ready(verified,InterlockedCompareExchange(reset,0,0)))
        return STATUS_DEVICE_NOT_READY;
    if(!fx_scanout_visible(&owner->session,source,visible))return STATUS_INVALID_PARAMETER;
    if(!InterlockedCompareExchange(reset,0,0))return STATUS_SUCCESS;
    fx_scanout_quarantine(&owner->session);return STATUS_DEVICE_NOT_READY;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS FerroxPresentScanout(FX_NATIVE_SCANOUT *owner,
    const DXGKARG_PRESENT_DISPLAYONLY *args,unsigned verified,volatile LONG *reset)
{
    if(!owner || !reset)return STATUS_INVALID_PARAMETER;
    if(InterlockedCompareExchange(reset,0,0)) {
        fx_scanout_quarantine(&owner->session);return STATUS_DEVICE_NOT_READY;
    }
    return FerroxPresentQualified(&owner->session.shadow,&owner->session.frame,
        args,verified,reset);
}
