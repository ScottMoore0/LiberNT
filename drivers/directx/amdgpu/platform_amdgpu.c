/*
 * PROJECT:     LiberNT AMD RDNA 2/3/4 WDDM 3.2 Display Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 SoftGpuPlatform scaffold for AMD RDNA 2/3/4 display & PM4 command rings
 */

#include "softgpu.h"
#include "softgpu_2d_core.h"
#include "amdgpu_proto.h"

#define AMDGPU_TAG 'GdmA'

typedef struct _AMDGPU_CONTEXT
{
    AMDGPU_PM4_RING GfxRing;
    BOOLEAN DisplayEnabled;
} AMDGPU_CONTEXT, *PAMDGPU_CONTEXT;

NTSTATUS SoftGpuPlatformValidatePdo(_In_ PDEVICE_OBJECT PhysicalDeviceObject)
{ return PhysicalDeviceObject != NULL ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER; }

NTSTATUS SoftGpuPlatformQueryStart(_In_ PSOFTGPU_DEVICE Device, _In_ PDXGK_INTERFACE DxgkInterface, _Out_ PSOFTGPU_PLATFORM_CONFIG Config)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(DxgkInterface);
    if (Config) RtlZeroMemory(Config, sizeof(*Config));
    return STATUS_NOT_SUPPORTED;
}

ULONG SoftGpuPlatformDmaBufferPrivateDataSize(VOID) { return 0; }
ULONG SoftGpuPlatformDmaBufferSegmentSet(VOID) { return 0; }
NTSTATUS SoftGpuPlatformStartScanout(_Inout_ PSOFTGPU_DEVICE Device) { UNREFERENCED_PARAMETER(Device); return STATUS_SUCCESS; }
NTSTATUS SoftGpuPlatformStopScanout(_Inout_ PSOFTGPU_DEVICE Device) { UNREFERENCED_PARAMETER(Device); return STATUS_SUCCESS; }
NTSTATUS SoftGpuPlatformSetPrimary(_Inout_ PSOFTGPU_DEVICE d, _In_ PHYSICAL_ADDRESS a, _In_ ULONG p, _In_ ULONG w, _In_ ULONG h, _In_ BOOLEAN v)
{ UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(p); UNREFERENCED_PARAMETER(w); UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(v); return STATUS_SUCCESS; }
NTSTATUS SoftGpuPlatformPresentDisplayOnly(_Inout_ PSOFTGPU_DEVICE d, _In_ const DXGKARG_PRESENT_DISPLAYONLY *p) { UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(p); return STATUS_NOT_SUPPORTED; }
NTSTATUS SoftGpuPlatformUpdatePointer(_Inout_ PSOFTGPU_DEVICE d) { UNREFERENCED_PARAMETER(d); return STATUS_NOT_SUPPORTED; }
VOID SoftGpuPlatformScanoutWritten(_Inout_ PSOFTGPU_DEVICE d, _In_ const RECT *r) { UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(r); }
VOID SoftGpuPlatformFillNodeMetadata(_In_ ULONG n, _Out_ DXGKARG_GETNODEMETADATA *m)
{
    static const WCHAR Name[] = L"AMD RDNA 3D";
    UNREFERENCED_PARAMETER(n);
    m->EngineType = DXGK_ENGINE_TYPE_3D;
    RtlCopyMemory(m->FriendlyName, Name, sizeof(Name));
}
VOID SoftGpuPlatformInitializeTiming(_Inout_ PSOFTGPU_DEVICE d) { if (d) InterlockedExchange(&d->ScanoutVBlankAvailable, 0); }
BOOLEAN SoftGpuPlatformWaitForVerticalBlank(_Inout_ PSOFTGPU_DEVICE d) { UNREFERENCED_PARAMETER(d); return FALSE; }
NTSTATUS SoftGpuPlatformQueryScanLine(_In_ PSOFTGPU_DEVICE d, _Inout_ PDXGKARG_GETSCANLINE g) { UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(g); return STATUS_NOT_SUPPORTED; }
MEMORY_CACHING_TYPE SoftGpuPlatformSegmentCacheType(VOID) { return MmCached; }
NTSTATUS SoftGpuPlatformSetDisplayPower(_Inout_ PSOFTGPU_DEVICE d, _In_ BOOLEAN o) { UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(o); return STATUS_SUCCESS; }
NTSTATUS SoftGpuPlatformQueryDescriptor(_In_ PSOFTGPU_DEVICE d, _Inout_ PDXGK_DEVICE_DESCRIPTOR desc) { UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(desc); return STATUS_MONITOR_NO_DESCRIPTOR; }
