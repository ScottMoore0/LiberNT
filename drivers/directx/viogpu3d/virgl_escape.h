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

#ifdef __cplusplus
extern "C" {
#endif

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
#define VIOGPU3D_MAX_ACTIVE_RESOURCES   128U

#ifndef VIOGPU3D_MAX_SUBMIT_BYTES
#define VIOGPU3D_MAX_SUBMIT_BYTES       (4U * 1024U * 1024U)
#endif

typedef struct _VIOGPU3D_ESCAPE_HDR
{
    uint32_t Magic;
    uint32_t Version;
    uint32_t Op;
    uint32_t Status;
} VIOGPU3D_ESCAPE_HDR;

typedef struct _VIOGPU3D_ESCAPE_QUERY_CAPS
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint64_t NegotiatedFeatures;
    uint32_t NumCapsets;
    uint32_t SupportedCapsetMask;
    uint32_t MaxSubmitBytes;
    uint32_t ActiveCtxCount;
    uint32_t ActiveResourceCount;
    uint32_t PendingFenceCount;
    uint64_t CompletedFenceId;
    uint64_t ResidentBytes;
} VIOGPU3D_ESCAPE_QUERY_CAPS;

typedef struct _VIOGPU3D_ESCAPE_CREATE_CTX
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CapsetId;
    uint32_t OutCtxId;
    char DebugName[64];
} VIOGPU3D_ESCAPE_CREATE_CTX;

typedef struct _VIOGPU3D_ESCAPE_CREATE_RES_3D
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CtxId;
    uint32_t Target;
    uint32_t Format;
    uint32_t Bind;
    uint32_t Width;
    uint32_t Height;
    uint32_t Depth;
    uint32_t OutResourceId;
    uint64_t SizeBytes;
} VIOGPU3D_ESCAPE_CREATE_RES_3D;

typedef struct _VIOGPU3D_ESCAPE_CREATE_BLOB
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CtxId;
    uint32_t BlobMem;
    uint32_t BlobFlags;
    uint32_t NrEntries;
    uint64_t BlobId;
    uint64_t SizeBytes;
    uint32_t OutResourceId;
    uint32_t Reserved;
} VIOGPU3D_ESCAPE_CREATE_BLOB;

typedef struct _VIOGPU3D_ESCAPE_SUBMIT_3D
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CtxId;
    uint32_t PayloadBytes;
    uint64_t OutFenceId;
} VIOGPU3D_ESCAPE_SUBMIT_3D;

typedef struct _VIOGPU3D_ESCAPE_WAIT_FENCE
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint64_t FenceId;
    uint64_t OutCurrentFenceId;
    uint32_t OutCompleted;
    uint32_t Reserved;
} VIOGPU3D_ESCAPE_WAIT_FENCE;

typedef struct _VIOGPU3D_ESCAPE_DESTROY_CTX
{
    VIOGPU3D_ESCAPE_HDR Hdr;
    uint32_t CtxId;
    uint32_t Reserved;
} VIOGPU3D_ESCAPE_DESTROY_CTX;

typedef struct _VIOGPU3D_TRACKED_RESOURCE
{
    uint32_t Active;
    uint32_t ResourceId;
    uint32_t CtxId;
    uint32_t IsBlob;
    uint32_t Resident;
    uint32_t Reserved;
    uint64_t SizeBytes;
} VIOGPU3D_TRACKED_RESOURCE;

typedef struct _VIOGPU3D_UMD_BRIDGE
{
    VIOGPU3D_CAPS *Caps;
    uint32_t ActiveCtxIds[VIOGPU3D_MAX_ACTIVE_CTX];
    uint64_t CompletedFenceId;
    uint64_t PendingFences[VIOGPU3D_MAX_PENDING_FENCES];
    uint32_t PendingFenceCount;
    VIOGPU3D_TRACKED_RESOURCE Resources[VIOGPU3D_MAX_ACTIVE_RESOURCES];
    uint32_t ActiveResourceCount;
    uint64_t ResidentBytes;
} VIOGPU3D_UMD_BRIDGE;

void VioGpu3dBridgeInit(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_CAPS *Caps);
int VioGpu3dBridgeQueryCaps(const VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_QUERY_CAPS *Req);
int VioGpu3dBridgeCreateCtx(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_CTX *Req, VIRTIO_GPU_CTX_CREATE *GpuCmdOut);
int VioGpu3dBridgeDestroyCtx(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId);
int VioGpu3dBridgeCreateResource3D(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_RES_3D *Req,
                                   VIRTIO_GPU_RESOURCE_CREATE_3D *GpuCmdOut);
int VioGpu3dBridgeCreateBlob(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_BLOB *Req,
                             VIRTIO_GPU_RESOURCE_CREATE_BLOB *GpuCmdOut);
int VioGpu3dBridgeDestroyResource(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId, uint32_t ResourceId);
int VioGpu3dBridgeSetResourceResidency(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t ResourceId, uint32_t Resident);
int VioGpu3dBridgeSubmit3D(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_SUBMIT_3D *Req,
                           const uint32_t *CmdWords, uint32_t WordCount, VIRTIO_GPU_CMD_SUBMIT *GpuCmdOut);
int VioGpu3dBridgeWaitFence(const VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_WAIT_FENCE *Req);
void VioGpu3dBridgeSignalFence(VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId);
int VioGpu3dBridgeIsFenceComplete(const VIOGPU3D_UMD_BRIDGE *Bridge, uint64_t FenceId);
int VioGpu3dBridgeDispatchEscape(VIOGPU3D_UMD_BRIDGE *Bridge, void *Data, size_t DataSize,
                                 VIRTIO_GPU_CTX_CREATE *OptCtxOut,
                                 VIRTIO_GPU_CMD_SUBMIT *OptSubmitOut,
                                 uint32_t *OutGpuCmdType);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_VIOGPU3D_VIRGL_ESCAPE_H */
