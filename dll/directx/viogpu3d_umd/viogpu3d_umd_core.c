/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 User-Mode Driver (viogpu3d_umd.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 D3D10/11/12 -> VirGL/Venus VIOGPU3D_ESCAPE command encoder
 */

#include <string.h>
#include "viogpu3d_umd.h"

int VioGpuUmdCreateContext(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                           uint32_t CapsetId, const char *DebugName)
{
    VIOGPU3D_ESCAPE_CREATE_CTX Req;
    VIRTIO_GPU_CTX_CREATE GpuCmd;
    size_t Len;

    if (!Dev || !Bridge)
        return 0;

    memset(Dev, 0, sizeof(*Dev));
    memset(&Req, 0, sizeof(Req));
    Req.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req.Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
    Req.CapsetId = CapsetId;
    if (DebugName)
    {
        Len = strlen(DebugName);
        if (Len >= sizeof(Req.DebugName))
            Len = sizeof(Req.DebugName) - 1U;
        memcpy(Req.DebugName, DebugName, Len);
    }

    if (!VioGpu3dBridgeCreateCtx(Bridge, &Req, &GpuCmd))
        return 0;

    Dev->CtxId = Req.OutCtxId;
    Dev->CapsetId = CapsetId;
    Dev->NextResHandle = 1U;
    return 1;
}

int VioGpuUmdDestroyContext(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge)
{
    uint32_t CtxId;

    if (!Dev || !Bridge || Dev->CtxId == 0U)
        return 0;

    CtxId = Dev->CtxId;
    if (!VioGpu3dBridgeDestroyCtx(Bridge, CtxId))
        return 0;

    memset(Dev, 0, sizeof(*Dev));
    return 1;
}

int VioGpuUmdCreateResource(VIOGPU_UMD_DEVICE *Dev, uint32_t Width, uint32_t Height,
                            uint32_t Format, uint32_t BindFlags, uint32_t *HandleOut)
{
    uint32_t i;
    uint32_t Handle;

    if (!Dev || Dev->CtxId == 0U || !HandleOut ||
        Width == 0U || Height == 0U ||
        Width > VIOGPU_UMD_MAX_DIMENSION || Height > VIOGPU_UMD_MAX_DIMENSION)
        return 0;

    for (i = 0; i < VIOGPU_UMD_MAX_RESOURCES; ++i)
    {
        if (!Dev->Resources[i].Active)
        {
            if (Dev->NextResHandle == 0U)
                Dev->NextResHandle = 1U;
            Handle = Dev->NextResHandle++;
            Dev->Resources[i].Active = 1U;
            Dev->Resources[i].Handle = Handle;
            Dev->Resources[i].Width = Width;
            Dev->Resources[i].Height = Height;
            Dev->Resources[i].Format = Format;
            Dev->Resources[i].BindFlags = BindFlags;
            Dev->ActiveResourceCount++;
            *HandleOut = Handle;
            return 1;
        }
    }
    return 0;
}

int VioGpuUmdDestroyResource(VIOGPU_UMD_DEVICE *Dev, uint32_t Handle)
{
    uint32_t i;

    if (!Dev || Dev->CtxId == 0U || Handle == 0U)
        return 0;

    for (i = 0; i < VIOGPU_UMD_MAX_RESOURCES; ++i)
    {
        if (Dev->Resources[i].Active && Dev->Resources[i].Handle == Handle)
        {
            memset(&Dev->Resources[i], 0, sizeof(Dev->Resources[i]));
            if (Dev->ActiveResourceCount > 0U)
                Dev->ActiveResourceCount--;
            return 1;
        }
    }
    return 0;
}

int VioGpuUmdRecordClear(VIOGPU_UMD_DEVICE *Dev, uint32_t BuffersMask,
                         uint32_t ColorRgbaBits, uint32_t DepthBits)
{
    if (!Dev || Dev->CtxId == 0U || Dev->CmdWordCount + 4U > VIOGPU_UMD_MAX_CMD_WORDS)
        return 0;

    Dev->CmdBuf[Dev->CmdWordCount++] = VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0U, 3U);
    Dev->CmdBuf[Dev->CmdWordCount++] = BuffersMask;
    Dev->CmdBuf[Dev->CmdWordCount++] = ColorRgbaBits;
    Dev->CmdBuf[Dev->CmdWordCount++] = DepthBits;
    return 1;
}

int VioGpuUmdRecordViewport(VIOGPU_UMD_DEVICE *Dev, uint32_t Width, uint32_t Height)
{
    if (!Dev || Dev->CtxId == 0U || Width == 0U || Height == 0U ||
        Width > VIOGPU_UMD_MAX_DIMENSION || Height > VIOGPU_UMD_MAX_DIMENSION ||
        Dev->CmdWordCount + 3U > VIOGPU_UMD_MAX_CMD_WORDS)
        return 0;

    Dev->CmdBuf[Dev->CmdWordCount++] = VIRGL_CMD0(VIRGL_CCMD_SET_VIEWPORT_STATE, 0U, 2U);
    Dev->CmdBuf[Dev->CmdWordCount++] = Width;
    Dev->CmdBuf[Dev->CmdWordCount++] = Height;
    return 1;
}

int VioGpuUmdRecordDraw(VIOGPU_UMD_DEVICE *Dev, uint32_t StartVertex, uint32_t VertexCount,
                        uint32_t Topology)
{
    if (!Dev || Dev->CtxId == 0U || VertexCount == 0U ||
        Dev->CmdWordCount + 4U > VIOGPU_UMD_MAX_CMD_WORDS)
        return 0;

    Dev->CmdBuf[Dev->CmdWordCount++] = VIRGL_CMD0(VIRGL_CCMD_DRAW_VBO, 0U, 3U);
    Dev->CmdBuf[Dev->CmdWordCount++] = StartVertex;
    Dev->CmdBuf[Dev->CmdWordCount++] = VertexCount;
    Dev->CmdBuf[Dev->CmdWordCount++] = Topology;
    return 1;
}

void VioGpuUmdResetCommands(VIOGPU_UMD_DEVICE *Dev)
{
    if (Dev)
        Dev->CmdWordCount = 0U;
}

int VioGpuUmdFlushToEscape(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                           VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut, uint64_t *FenceIdOut)
{
    VIOGPU3D_ESCAPE_SUBMIT_3D SubReq;

    if (!Dev || !Bridge || !GpuCmdOut || Dev->CtxId == 0U || Dev->CmdWordCount == 0U)
        return 0;

    memset(&SubReq, 0, sizeof(SubReq));
    SubReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    SubReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    SubReq.Hdr.Op = VIOGPU3D_ESC_SUBMIT_3D;
    SubReq.CtxId = Dev->CtxId;
    SubReq.PayloadBytes = Dev->CmdWordCount * 4U;

    if (!VioGpu3dBridgeSubmit3D(Bridge, &SubReq, Dev->CmdBuf, Dev->CmdWordCount, GpuCmdOut))
        return 0;

    Dev->LastFenceId = SubReq.OutFenceId;
    Dev->CmdWordCount = 0U;
    if (FenceIdOut)
        *FenceIdOut = SubReq.OutFenceId;
    return 1;
}

int VioGpuUmdSubmitSingleFrame(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                               uint32_t Width, uint32_t Height, uint32_t ColorRgba,
                               uint32_t VertexCount, VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut,
                               uint64_t *FenceIdOut)
{
    uint32_t ResHandle = 0U;
    uint32_t SavedCmdWords;
    int Ok;

    if (!Dev || !Bridge || !GpuCmdOut || !FenceIdOut ||
        Width == 0U || Height == 0U || VertexCount == 0U)
        return 0;

    SavedCmdWords = Dev->CmdWordCount;
    if (!VioGpuUmdCreateResource(Dev, Width, Height, 1U, 1U, &ResHandle))
        return 0;

    Ok = VioGpuUmdRecordViewport(Dev, Width, Height) &&
         VioGpuUmdRecordClear(Dev, 0x03U, ColorRgba, 0x3F800000U) &&
         VioGpuUmdRecordDraw(Dev, 0U, VertexCount, 4U) &&
         VioGpuUmdFlushToEscape(Dev, Bridge, GpuCmdOut, FenceIdOut);

    if (!Ok)
        Dev->CmdWordCount = SavedCmdWords;

    (void)VioGpuUmdDestroyResource(Dev, ResHandle);
    return Ok ? 1 : 0;
}

int VioGpuUmdQueryFenceComplete(const VIOGPU_UMD_DEVICE *Dev, const VIOGPU3D_UMD_BRIDGE *Bridge,
                                uint64_t FenceId)
{
    if (!Dev || !Bridge || Dev->CtxId == 0U || FenceId == 0ULL || FenceId > Dev->LastFenceId)
        return 0;
    return VioGpu3dBridgeIsFenceComplete(Bridge, FenceId);
}

int VioGpuUmdBuildQueryCapsPacket(VIOGPU3D_ESCAPE_QUERY_CAPS *Req)
{
    if (!Req)
        return 0;

    memset(Req, 0, sizeof(*Req));
    Req->Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req->Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req->Hdr.Op = VIOGPU3D_ESC_QUERY_CAPS;
    return 1;
}

int VioGpuUmdBuildCreateCtxPacket(uint32_t CapsetId, const char *DebugName,
                                  VIOGPU3D_ESCAPE_CREATE_CTX *Req)
{
    size_t Len;

    if (!Req || CapsetId < VIRTIO_GPU_CAPSET_VIRGL || CapsetId > VIRTIO_GPU_CAPSET_CROSS_DOMAIN)
        return 0;

    memset(Req, 0, sizeof(*Req));
    Req->Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req->Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req->Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
    Req->CapsetId = CapsetId;
    if (DebugName)
    {
        Len = strlen(DebugName);
        if (Len >= sizeof(Req->DebugName))
            Len = sizeof(Req->DebugName) - 1U;
        memcpy(Req->DebugName, DebugName, Len);
    }
    return 1;
}

int VioGpuUmdBuildDestroyCtxPacket(uint32_t CtxId, VIOGPU3D_ESCAPE_DESTROY_CTX *Req)
{
    if (!Req || CtxId == 0U)
        return 0;

    memset(Req, 0, sizeof(*Req));
    Req->Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req->Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req->Hdr.Op = VIOGPU3D_ESC_DESTROY_CONTEXT;
    Req->CtxId = CtxId;
    return 1;
}

int VioGpuUmdBuildSubmitPacket(const VIOGPU_UMD_DEVICE *Dev, void *OutBuf,
                               size_t OutCap, size_t *OutBytes)
{
    VIOGPU3D_ESCAPE_SUBMIT_3D *Req;
    size_t PayloadBytes;
    size_t TotalBytes;

    if (!Dev || !OutBuf || !OutBytes || Dev->CtxId == 0U ||
        Dev->CmdWordCount == 0U || Dev->CmdWordCount > VIOGPU_UMD_MAX_CMD_WORDS)
        return 0;

    PayloadBytes = (size_t)Dev->CmdWordCount * sizeof(uint32_t);
    TotalBytes = sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D) + PayloadBytes;
    if (OutCap < TotalBytes)
        return 0;

    Req = (VIOGPU3D_ESCAPE_SUBMIT_3D *)OutBuf;
    memset(Req, 0, sizeof(*Req));
    Req->Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req->Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req->Hdr.Op = VIOGPU3D_ESC_SUBMIT_3D;
    Req->CtxId = Dev->CtxId;
    Req->PayloadBytes = (uint32_t)PayloadBytes;
    memcpy((uint8_t *)OutBuf + sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D), Dev->CmdBuf, PayloadBytes);
    *OutBytes = TotalBytes;
    return 1;
}

int VioGpuUmdBuildWaitFencePacket(uint64_t FenceId, VIOGPU3D_ESCAPE_WAIT_FENCE *Req)
{
    if (!Req || FenceId == 0ULL)
        return 0;

    memset(Req, 0, sizeof(*Req));
    Req->Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    Req->Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    Req->Hdr.Op = VIOGPU3D_ESC_WAIT_FENCE;
    Req->FenceId = FenceId;
    return 1;
}
