/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 User-Mode Driver (viogpu3d_umd.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 OpenAdapter10_2 & OpenAdapter12 DLL entrypoints
 */

#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <windows.h>
#include "viogpu3d_umd.h"

#define VIOGPU3D_UMD_ADAPTER_MAGIC 0x56473344U /* "VG3D" */

typedef struct _VIOGPU3D_UMD_ADAPTER_HANDLE
{
    ULONG Magic;
    ULONG ApiLevel;
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU_UMD_DEVICE DefaultDev;
} VIOGPU3D_UMD_ADAPTER_HANDLE;

HRESULT WINAPI OpenAdapter10_2(void *pOpenData)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter;
    if (!pOpenData)
        return E_INVALIDARG;

    Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Adapter));
    if (!Adapter)
        return E_OUTOFMEMORY;

    Adapter->Magic = VIOGPU3D_UMD_ADAPTER_MAGIC;
    Adapter->ApiLevel = 11U;
    VioGpu3dCapsInit(&Adapter->Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1U, 2U);
    VioGpu3dBridgeInit(&Adapter->Bridge, &Adapter->Caps);
    VioGpuUmdCreateContext(&Adapter->DefaultDev, &Adapter->Bridge, 1U, "d3d11_virgl");

    *(void **)pOpenData = Adapter;
    return S_OK;
}

HRESULT WINAPI OpenAdapter12(void *pOpenData)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter;
    if (!pOpenData)
        return E_INVALIDARG;

    Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Adapter));
    if (!Adapter)
        return E_OUTOFMEMORY;

    Adapter->Magic = VIOGPU3D_UMD_ADAPTER_MAGIC;
    Adapter->ApiLevel = 12U;
    VioGpu3dCapsInit(&Adapter->Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1U, 2U);
    VioGpu3dBridgeInit(&Adapter->Bridge, &Adapter->Caps);
    VioGpuUmdCreateContext(&Adapter->DefaultDev, &Adapter->Bridge, 2U, "d3d12_venus");

    *(void **)pOpenData = Adapter;
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD Reason, LPVOID Reserved)
{
    (void)hInst;
    (void)Reason;
    (void)Reserved;
    return TRUE;
}
