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

int VioGpuUmdCreateResource(VIOGPU_UMD_DEVICE *Dev, uint32_t Width, uint32_t Height,
                            uint32_t Format, uint32_t BindFlags, uint32_t *HandleOut)
{
    uint32_t i;
    if (!Dev || Dev->CtxId == 0U || Width == 0U || Height == 0U || !HandleOut)
        return 0;

    for (i = 0; i < VIOGPU_UMD_MAX_RESOURCES; ++i)
    {
        if (!Dev->Resources[i].Active)
        {
            Dev->Resources[i].Active = 1U;
            Dev->Resources[i].Handle = Dev->NextResHandle++;
            Dev->Resources[i].Width = Width;
            Dev->Resources[i].Height = Height;
            Dev->Resources[i].Format = Format;
            Dev->Resources[i].BindFlags = BindFlags;
            *HandleOut = Dev->Resources[i].Handle;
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
