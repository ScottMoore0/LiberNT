/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 User-Mode Driver (viogpu3d_umd.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 OpenAdapter10_2 & OpenAdapter12 DLL entrypoints
 */

#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <windows.h>
#include "viogpu3d_umd.h"

#define VIOGPU3D_UMD_ADAPTER_MAGIC 0x56473344U
#define VIOGPU3D_KMT_MAX_ADAPTERS  16U

typedef UINT VIOGPU_KMT_HANDLE;

typedef struct _VIOGPU_KMT_ADAPTERINFO
{
    VIOGPU_KMT_HANDLE hAdapter;
    LUID AdapterLuid;
    ULONG NumOfSources;
    BOOL bPrecisePresentRegionsPreferred;
} VIOGPU_KMT_ADAPTERINFO;

typedef struct _VIOGPU_KMT_ENUMADAPTERS2
{
    ULONG NumAdapters;
    VIOGPU_KMT_ADAPTERINFO *pAdapters;
} VIOGPU_KMT_ENUMADAPTERS2;

typedef struct _VIOGPU_KMT_CLOSEADAPTER
{
    VIOGPU_KMT_HANDLE hAdapter;
} VIOGPU_KMT_CLOSEADAPTER;

typedef struct _VIOGPU_KMT_ESCAPE
{
    VIOGPU_KMT_HANDLE hAdapter;
    VIOGPU_KMT_HANDLE hDevice;
    ULONG Type;
    ULONG Flags;
    VOID *pPrivateDriverData;
    UINT PrivateDriverDataSize;
    VIOGPU_KMT_HANDLE hContext;
} VIOGPU_KMT_ESCAPE;

typedef LONG (APIENTRY *PFN_VIOGPU_ENUMADAPTERS2)(VIOGPU_KMT_ENUMADAPTERS2 *);
typedef LONG (APIENTRY *PFN_VIOGPU_CLOSEADAPTER)(const VIOGPU_KMT_CLOSEADAPTER *);
typedef LONG (APIENTRY *PFN_VIOGPU_ESCAPE)(const VIOGPU_KMT_ESCAPE *);

typedef struct _VIOGPU3D_UMD_ADAPTER_HANDLE
{
    ULONG Magic;
    ULONG ApiLevel;
    BOOL KernelConnected;
    VIOGPU_KMT_HANDLE KmtAdapter;
    PFN_VIOGPU_ESCAPE PfnEscape;
    PFN_VIOGPU_CLOSEADAPTER PfnCloseAdapter;
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU_UMD_DEVICE DefaultDev;
} VIOGPU3D_UMD_ADAPTER_HANDLE;

static BOOL
VioGpuUmdSendKmtEscape(VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter, void *Buf, UINT BufSize)
{
    VIOGPU_KMT_ESCAPE Esc;

    if (!Adapter || !Adapter->KernelConnected || !Adapter->PfnEscape || !Buf || BufSize == 0U)
        return FALSE;

    ZeroMemory(&Esc, sizeof(Esc));
    Esc.hAdapter = Adapter->KmtAdapter;
    Esc.Type = 0U;
    Esc.pPrivateDriverData = Buf;
    Esc.PrivateDriverDataSize = BufSize;
    return Adapter->PfnEscape(&Esc) == STATUS_SUCCESS;
}

static BOOL
VioGpuUmdTryConnectKernel(VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter, uint32_t CapsetId, const char *DebugName)
{
    HMODULE Gdi32;
    PFN_VIOGPU_ENUMADAPTERS2 PfnEnum;
    PFN_VIOGPU_CLOSEADAPTER PfnClose;
    PFN_VIOGPU_ESCAPE PfnEsc;
    VIOGPU_KMT_ADAPTERINFO Infos[VIOGPU3D_KMT_MAX_ADAPTERS];
    VIOGPU_KMT_ENUMADAPTERS2 EnumArg;
    ULONG i;

    Gdi32 = GetModuleHandleW(L"gdi32.dll");
    if (!Gdi32)
        Gdi32 = LoadLibraryW(L"gdi32.dll");
    if (!Gdi32)
        return FALSE;

    PfnEnum = (PFN_VIOGPU_ENUMADAPTERS2)GetProcAddress(Gdi32, "D3DKMTEnumAdapters2");
    PfnClose = (PFN_VIOGPU_CLOSEADAPTER)GetProcAddress(Gdi32, "D3DKMTCloseAdapter");
    PfnEsc = (PFN_VIOGPU_ESCAPE)GetProcAddress(Gdi32, "D3DKMTEscape");
    if (!PfnEnum || !PfnClose || !PfnEsc)
        return FALSE;

    ZeroMemory(Infos, sizeof(Infos));
    EnumArg.NumAdapters = VIOGPU3D_KMT_MAX_ADAPTERS;
    EnumArg.pAdapters = Infos;
    if (PfnEnum(&EnumArg) != STATUS_SUCCESS || EnumArg.NumAdapters == 0U)
        return FALSE;

    if (EnumArg.NumAdapters > VIOGPU3D_KMT_MAX_ADAPTERS)
        EnumArg.NumAdapters = VIOGPU3D_KMT_MAX_ADAPTERS;

    for (i = 0; i < EnumArg.NumAdapters; ++i)
    {
        VIOGPU3D_ESCAPE_QUERY_CAPS QReq;
        VIOGPU3D_ESCAPE_CREATE_CTX CtxReq;
        VIOGPU_KMT_ESCAPE Esc;

        if (Infos[i].hAdapter == 0U)
            continue;

        if (VioGpuUmdBuildQueryCapsPacket(&QReq))
        {
            ZeroMemory(&Esc, sizeof(Esc));
            Esc.hAdapter = Infos[i].hAdapter;
            Esc.Type = 0U;
            Esc.pPrivateDriverData = &QReq;
            Esc.PrivateDriverDataSize = sizeof(QReq);
            if (PfnEsc(&Esc) == STATUS_SUCCESS &&
                VioGpuUmdBuildCreateCtxPacket(CapsetId, DebugName, &CtxReq))
            {
                Esc.pPrivateDriverData = &CtxReq;
                Esc.PrivateDriverDataSize = sizeof(CtxReq);
                if (PfnEsc(&Esc) == STATUS_SUCCESS && CtxReq.OutCtxId != 0U)
                {
                    ULONG j;
                    for (j = 0; j < EnumArg.NumAdapters; ++j)
                    {
                        if (j != i && Infos[j].hAdapter != 0U)
                        {
                            VIOGPU_KMT_CLOSEADAPTER Cl = { Infos[j].hAdapter };
                            (void)PfnClose(&Cl);
                        }
                    }
                    Adapter->KernelConnected = TRUE;
                    Adapter->KmtAdapter = Infos[i].hAdapter;
                    Adapter->PfnEscape = PfnEsc;
                    Adapter->PfnCloseAdapter = PfnClose;
                    ZeroMemory(&Adapter->DefaultDev, sizeof(Adapter->DefaultDev));
                    Adapter->DefaultDev.CtxId = CtxReq.OutCtxId;
                    Adapter->DefaultDev.CapsetId = CapsetId;
                    Adapter->DefaultDev.NextResHandle = 1U;
                    return TRUE;
                }
            }
        }
    }

    for (i = 0; i < EnumArg.NumAdapters; ++i)
    {
        if (Infos[i].hAdapter != 0U)
        {
            VIOGPU_KMT_CLOSEADAPTER Cl = { Infos[i].hAdapter };
            (void)PfnClose(&Cl);
        }
    }
    return FALSE;
}

static HRESULT
VioGpuUmdOpenCommon(void *pOpenData, ULONG ApiLevel, uint32_t CapsetId, const char *DebugName)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter;
    if (!pOpenData)
        return E_INVALIDARG;

    Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Adapter));
    if (!Adapter)
        return E_OUTOFMEMORY;

    Adapter->Magic = VIOGPU3D_UMD_ADAPTER_MAGIC;
    Adapter->ApiLevel = ApiLevel;
    VioGpu3dCapsInit(&Adapter->Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1U, 2U);
    VioGpu3dBridgeInit(&Adapter->Bridge, &Adapter->Caps);

    if (!VioGpuUmdTryConnectKernel(Adapter, CapsetId, DebugName))
    {
        if (!VioGpuUmdCreateContext(&Adapter->DefaultDev, &Adapter->Bridge, CapsetId, DebugName))
        {
            HeapFree(GetProcessHeap(), 0, Adapter);
            return E_FAIL;
        }
    }

    *(void **)pOpenData = Adapter;
    return S_OK;
}

HRESULT WINAPI OpenAdapter10_2(void *pOpenData)
{
    return VioGpuUmdOpenCommon(pOpenData, 11U, VIRTIO_GPU_CAPSET_VIRGL2, "d3d11_virgl");
}

HRESULT WINAPI OpenAdapter12(void *pOpenData)
{
    return VioGpuUmdOpenCommon(pOpenData, 12U, VIRTIO_GPU_CAPSET_VENUS, "d3d12_venus");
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

    if (Adapter->KernelConnected)
    {
        uint8_t Packet[sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D) + VIOGPU_UMD_MAX_CMD_WORDS * sizeof(uint32_t)];
        size_t PacketBytes = 0;
        uint32_t SavedWords = Adapter->DefaultDev.CmdWordCount;
        VIOGPU3D_ESCAPE_SUBMIT_3D *SubReq;

        if (!VioGpuUmdRecordViewport(&Adapter->DefaultDev, Width, Height) ||
            !VioGpuUmdRecordClear(&Adapter->DefaultDev, 0x01U, ColorRgba, 0x3F800000U) ||
            !VioGpuUmdRecordDraw(&Adapter->DefaultDev, 0U, VertexCount, 4U) ||
            !VioGpuUmdBuildSubmitPacket(&Adapter->DefaultDev, Packet, sizeof(Packet), &PacketBytes))
        {
            Adapter->DefaultDev.CmdWordCount = SavedWords;
            return E_FAIL;
        }
        if (!VioGpuUmdSendKmtEscape(Adapter, Packet, (UINT)PacketBytes))
        {
            Adapter->DefaultDev.CmdWordCount = SavedWords;
            return E_FAIL;
        }
        SubReq = (VIOGPU3D_ESCAPE_SUBMIT_3D *)Packet;
        Adapter->DefaultDev.CmdWordCount = 0U;
        Adapter->DefaultDev.LastFenceId = SubReq->OutFenceId;
        *FenceIdOut = SubReq->OutFenceId;
        return S_OK;
    }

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

    if (Adapter->KernelConnected)
    {
        VIOGPU3D_ESCAPE_WAIT_FENCE WReq;
        if (!VioGpuUmdBuildWaitFencePacket(FenceId, &WReq) ||
            !VioGpuUmdSendKmtEscape(Adapter, &WReq, sizeof(WReq)))
        {
            return E_FAIL;
        }
        *CompletedOut = WReq.OutCompleted;
        return S_OK;
    }

    *CompletedOut = (ULONG)VioGpuUmdQueryFenceComplete(&Adapter->DefaultDev, &Adapter->Bridge, FenceId);
    return S_OK;
}

HRESULT WINAPI CloseAdapter12(void *AdapterHandle)
{
    VIOGPU3D_UMD_ADAPTER_HANDLE *Adapter = (VIOGPU3D_UMD_ADAPTER_HANDLE *)AdapterHandle;
    if (!Adapter || Adapter->Magic != VIOGPU3D_UMD_ADAPTER_MAGIC)
        return E_INVALIDARG;

    if (Adapter->KernelConnected)
    {
        VIOGPU3D_ESCAPE_DESTROY_CTX DReq;
        VIOGPU_KMT_CLOSEADAPTER Cl;
        if (VioGpuUmdBuildDestroyCtxPacket(Adapter->DefaultDev.CtxId, &DReq))
            (void)VioGpuUmdSendKmtEscape(Adapter, &DReq, sizeof(DReq));
        if (Adapter->PfnCloseAdapter && Adapter->KmtAdapter != 0U)
        {
            Cl.hAdapter = Adapter->KmtAdapter;
            (void)Adapter->PfnCloseAdapter(&Cl);
        }
    }
    else
    {
        (void)VioGpuUmdDestroyContext(&Adapter->DefaultDev, &Adapter->Bridge);
    }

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
