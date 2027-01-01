/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 DxgkDdiEscape ABI for VirGL/Venus 3D UMD command submission
 */

#ifndef LIBERNT_VIOGPU3D_VIRGL_ESCAPE_H
#define LIBERNT_VIOGPU3D_VIRGL_ESCAPE_H

#include <stdint.h>
#include <stddef.h>
#include "viogpu3d_proto.h"

#define VIOGPU3D_ESCAPE_MAGIC           0x56334445U /* "V3DE" */
#define VIOGPU3D_ESCAPE_VERSION         1U

#define VIOGPU3D_ESC_QUERY_CAPS         1U
#define VIOGPU3D_ESC_CREATE_CONTEXT     2U
#define VIOGPU3D_ESC_DESTROY_CONTEXT    3U
#define VIOGPU3D_ESC_CREATE_RESOURCE_3D 4U
#define VIOGPU3D_ESC_SUBMIT_3D          5U
#define VIOGPU3D_ESC_CREATE_BLOB        6U
#define VIOGPU3D_ESC_WAIT_FENCE         7U

/* VirGL command header encoding (length in dwords [31:16], obj [15:8], cmd [7:0]) */
#define VIRGL_CMD0(cmd, obj, len) \
    (((uint32_t)(cmd) & 0xFFU) | (((uint32_t)(obj) & 0xFFU) << 8) | (((uint32_t)(len) & 0xFFFFU) << 16))

#define VIRGL_CCMD_CREATE_OBJECT        2U
#define VIRGL_CCMD_SET_VIEWPORT_STATE   7U
#define VIRGL_CCMD_CLEAR                12U
#define VIRGL_CCMD_DRAW_VBO             13U

#define VIOGPU3D_MAX_ACTIVE_CTX         32U
#define VIOGPU3D_MAX_PENDING_FENCES     64U

typedef struct _VIOGPU3D_ESCAPE_HDR
{
    uint32_t Magic;
    uint32_t Version;
    uint32_t Op;
    uint32_t Status;
} VIOGPU3D_ESCAPE_HDR;

typedef struct _VIOGPU3D_ESCAPE_CREATE_CTX
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CapsetId;
    uint32_t OutCtxId;
    char DebugName[64];
} VIOGPU3D_ESCAPE_CREATE_CTX;

typedef struct _VIOGPU3D_ESCAPE_SUBMIT_3D
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CtxId;
    uint32_t PayloadBytes;
    uint64_t OutFenceId;
} VIOGPU3D_ESCAPE_SUBMIT_3D;

typedef struct _VIOGPU3D_UMD_BRIDGE
{
    VIOGPU3D_CAPS *Caps;
    uint32_t ActiveCtxIds[VIOGPU3D_MAX_ACTIVE_CTX];
    uint64_t CompletedFenceId;
    uint64_t PendingFences[VIOGPU3D_MAX_PENDING_FENCES];
    uint32_t PendingFenceCount;
} VIOGPU3D_UMD_BRIDGE;

void VioGpu3dBridgeInit(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_CAPS *Caps);
int VioGpu3dBridgeCreateCtx(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_CTX *Req, VIRTIO_GPU_CTX_CREATE *GpuCmdOut);
int VioGpu3dBridgeDestroyCtx(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId);
int VioGpu3dBridgeSubmit3D(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_SUBMIT_3D *Req,
                           const uint32_t *CmdWords, uint32_t WordCount, VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut);
void VioGpu3dBridgeSignalFence(VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId);
int VioGpu3dBridgeIsFenceComplete(const VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId);

#endif /* LIBERNT_VIOGPU3D_VIRGL_ESCAPE_H */
