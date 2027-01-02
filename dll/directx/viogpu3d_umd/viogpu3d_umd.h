/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 User-Mode Driver (viogpu3d_umd.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 D3D10/11/12 -> VirGL/Venus VIOGPU3D_ESCAPE command encoder
 */

#ifndef LIBERNT_VIOGPU3D_UMD_H
#define LIBERNT_VIOGPU3D_UMD_H

#include <stdint.h>
#include <stddef.h>
#include "virgl_escape.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VIOGPU_UMD_MAX_CMD_WORDS    256U
#define VIOGPU_UMD_MAX_RESOURCES    32U
#define VIOGPU_UMD_MAX_DIMENSION    16384U

typedef struct _VIOGPU_UMD_RESOURCE
{
    uint32_t Active;
    uint32_t Handle;
    uint32_t Width;
    uint32_t Height;
    uint32_t Format;
    uint32_t BindFlags;
} VIOGPU_UMD_RESOURCE;

typedef struct _VIOGPU_UMD_DEVICE
{
    uint32_t CtxId;
    uint32_t CapsetId;
    uint32_t NextResHandle;
    uint32_t CmdWordCount;
    uint32_t ActiveResourceCount;
    uint32_t CmdBuf[VIOGPU_UMD_MAX_CMD_WORDS];
    VIOGPU_UMD_RESOURCE Resources[VIOGPU_UMD_MAX_RESOURCES];
    uint64_t LastFenceId;
} VIOGPU_UMD_DEVICE;

int VioGpuUmdCreateContext(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                           uint32_t CapsetId, const char *DebugName);
int VioGpuUmdDestroyContext(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge);
int VioGpuUmdCreateResource(VIOGPU_UMD_DEVICE *Dev, uint32_t Width, uint32_t Height,
                            uint32_t Format, uint32_t BindFlags, uint32_t *HandleOut);
int VioGpuUmdDestroyResource(VIOGPU_UMD_DEVICE *Dev, uint32_t Handle);
int VioGpuUmdRecordClear(VIOGPU_UMD_DEVICE *Dev, uint32_t BuffersMask,
                         uint32_t ColorRgbaBits, uint32_t DepthBits);
int VioGpuUmdRecordViewport(VIOGPU_UMD_DEVICE *Dev, uint32_t Width, uint32_t Height);
int VioGpuUmdRecordDraw(VIOGPU_UMD_DEVICE *Dev, uint32_t StartVertex, uint32_t VertexCount,
                        uint32_t Topology);
void VioGpuUmdResetCommands(VIOGPU_UMD_DEVICE *Dev);
int VioGpuUmdFlushToEscape(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                           VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut, uint64_t *FenceIdOut);
int VioGpuUmdSubmitSingleFrame(VIOGPU_UMD_DEVICE *Dev, VIOGPU3D_UMD_BRIDGE *Bridge,
                               uint32_t Width, uint32_t Height, uint32_t ColorRgba,
                               uint32_t VertexCount, VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut,
                               uint64_t *FenceIdOut);
int VioGpuUmdQueryFenceComplete(const VIOGPU_UMD_DEVICE *Dev, const VIOGPU3D_UMD_BRIDGE *Bridge,
                                uint64_t FenceId);
int VioGpuUmdBuildQueryCapsPacket(VIOGPU3D_ESCAPE_QUERY_CAPS *Req);
int VioGpuUmdBuildCreateCtxPacket(uint32_t CapsetId, const char *DebugName,
                                  VIOGPU3D_ESCAPE_CREATE_CTX *Req);
int VioGpuUmdBuildDestroyCtxPacket(uint32_t CtxId, VIOGPU3D_ESCAPE_DESTROY_CTX *Req);
int VioGpuUmdBuildSubmitPacket(const VIOGPU_UMD_DEVICE *Dev, void *OutBuf,
                               size_t OutCap, size_t *OutBytes);
int VioGpuUmdBuildWaitFencePacket(uint64_t FenceId, VIOGPU3D_ESCAPE_WAIT_FENCE *Req);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_VIOGPU3D_UMD_H */
