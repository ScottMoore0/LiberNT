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
    if (!VioGpuUmdCreateContext(&Adapter->DefaultDev, &Adapter->Bridge, VIRTIO_GPU_CAPSET_VIRGL2, "d3d11_virgl"))
    {
        HeapFree(GetProcessHeap(), 0, Adapter);
        return E_FAIL;
    }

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
    if (!VioGpuUmdCreateContext(&Adapter->DefaultDev, &Adapter->Bridge, VIRTIO_GPU_CAPSET_VENUS, "d3d12_venus"))
    {
        HeapFree(GetProcessHeap(), 0, Adapter);
        return E_FAIL;
    }

    *(void **)pOpenData = Adapter;
    return S_OK;
}

HRESULT WINAPI VioGpuUmdSubmitFrame3D(void *AdapterHandle, ULONG Width, ULONG Height,
                                      ULONG ColorRgba, ULONG VertexCount, ULONGLONG *FenceIdOut)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)AdapterHandle;
    VIRTIO_GPU_CMD_SUBMIT GpuCmd;
    uint64_t FenceId = 0;

    if (!Adapter || Adapter->Magic != VIOGPU3D_UMD_ADAPTER_MAGIC ||
        Width == 0 || Height == 0 || VertexCount == 0 || !FenceIdOut)
        return E_INVALIDARG;

    if (!VioGpuUmdSubmitSingleFrame(&Adapter->DefaultDev, &Adapter->Bridge,
                                    Width, Height, ColorRgba, VertexCount, &GpuCmd, &FenceId))
        return E_FAIL;

    *FenceIdOut = FenceId;
    return S_OK;
}

HRESULT WINAPI VioGpuUmdWaitFence3D(void *AdapterHandle, ULONGLONG FenceId, ULONG *CompletedOut)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)AdapterHandle;

    if (!Adapter || Adapter->Magic != VIOGPU3D_UMD_ADAPTER_MAGIC || FenceId == 0ULL || !CompletedOut)
        return E_INVALIDARG;

    *CompletedOut = (ULONG)VioGpuUmdQueryFenceComplete(&Adapter->DefaultDev, &Adapter->Bridge, FenceId);
    return S_OK;
}

HRESULT WINAPI CloseAdapter12(void *AdapterHandle)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)AdapterHandle;
    if (!Adapter || Adapter->Magic != VIOGPU3D_UMD_ADAPTER_MAGIC)
        return E_INVALIDARG;

    (void)VioGpuUmdDestroyContext(&Adapter->DefaultDev, &Adapter->Bridge);
    Adapter->Magic = 0;
    HeapFree(GetProcessHeap(), 0, Adapter);
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD Reason, LPVOID Reserved)
{
    (void)hInst;
    (void)Reason;
    (void)Reserved;
    return TRUE;
}
