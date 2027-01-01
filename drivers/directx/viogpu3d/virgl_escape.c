/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 DxgkDdiEscape ABI for VirGL/Venus 3D UMD command submission
 */

#include <string.h>
#include "virgl_escape.h"

void VioGpu3dBridgeInit(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_CAPS *Caps)
{
    if (!Bridge)
        return;
    memset(Bridge, 0, sizeof(*Bridge));
    Bridge->Caps = Caps;
}

static int FindCtxSlot(const VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId)
{
    uint32_t i;
    for (i = 0; i < VIOGPU3D_MAX_ACTIVE_CTX; ++i)
    {
        if (Bridge->ActiveCtxIds[i] == CtxId)
            return (int)i;
    }
    return -1;
}

int VioGpu3dBridgeCreateCtx(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_CTX *Req, VIRTIO_GPU_CTX_CREATE *GpuCmdOut)
{
    int Slot;
    uint32_t CtxId;

    if (!Bridge || !Bridge->Caps || !Req || !GpuCmdOut)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC || Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_CREATE_CONTEXT)
        return 0;

    Slot = FindCtxSlot(Bridge, 0U);
    if (Slot < 0)
        return 0;

    CtxId = VioGpu3dAllocContextId(Bridge->Caps);
    if (!VioGpu3dBuildCtxCreate(GpuCmdOut, CtxId, Req->CapsetId, Req->DebugName))
        return 0;

    Bridge->ActiveCtxIds[Slot] = CtxId;
    Req->OutCtxId = CtxId;
    Req->Hdr.Status = 0U;
    return 1;
}

int VioGpu3dBridgeDestroyCtx(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId)
{
    int Slot;
    if (!Bridge || CtxId == 0U)
        return 0;
    Slot = FindCtxSlot(Bridge, CtxId);
    if (Slot < 0)
        return 0;
    Bridge->ActiveCtxIds[Slot] = 0U;
    return 1;
}

static int ValidateVirglStream(const uint32_t *Words, uint32_t WordCount)
{
    uint32_t Pos = 0;
    if (!Words || WordCount == 0U)
        return 0;
    while (Pos < WordCount)
    {
        uint32_t Hdr = Words[Pos];
        uint32_t Len = (Hdr >> 16) & 0xFFFFU;
        if (Pos + 1U + Len > WordCount)
            return 0;
        Pos += 1U + Len;
    }
    return 1;
}

int VioGpu3dBridgeSubmit3D(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_SUBMIT_3D *Req,
                           const uint32_t *CmdWords, uint32_t WordCount, VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut)
{
    uint64_t FenceId;

    if (!Bridge || !Bridge->Caps || !Req || !GpuCmdOut)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC || Req->Hdr.Op != VIOGPU3D_ESC_SUBMIT_3D)
        return 0;
    if (Req->CtxId == 0U || FindCtxSlot(Bridge, Req->CtxId) < 0)
        return 0;
    if (Req->PayloadBytes != WordCount * 4U || !ValidateVirglStream(CmdWords, WordCount))
        return 0;
    if (Bridge->PendingFenceCount >= VIOGPU3D_MAX_PENDING_FENCES)
        return 0;

    FenceId = VioGpu3dAllocFenceId(Bridge->Caps);
    if (!VioGpu3dBuildSubmit3D(GpuCmdOut, Req->CtxId, FenceId, Req->PayloadBytes))
        return 0;

    Bridge->PendingFences[Bridge->PendingFenceCount++] = FenceId;
    Req->OutFenceId = FenceId;
    Req->Hdr.Status = 0U;
    return 1;
}

void VioGpu3dBridgeSignalFence(VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId)
{
    uint32_t i, Out = 0;
    if (!Bridge)
        return;
    if (FenceId > Bridge->CompletedFenceId)
        Bridge->CompletedFenceId = FenceId;
    for (i = 0; i < Bridge->PendingFenceCount; ++i)
    {
        if (Bridge->PendingFences[i] > Bridge->CompletedFenceId)
            Bridge->PendingFences[Out++] = Bridge->PendingFences[i];
    }
    Bridge->PendingFenceCount = Out;
}

int VioGpu3dBridgeIsFenceComplete(const VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId)
{
    if (!Bridge || FenceId == 0U)
        return 0;
    return (Bridge->CompletedFenceId >= FenceId) ? 1 : 0;
}
