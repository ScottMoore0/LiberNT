/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OASIS VirtIO 1.2 GPU (2D, VirGL, Venus 3D) protocol definitions
 */

#ifndef LIBERNT_VIOGPU3D_PROTO_H
#define LIBERNT_VIOGPU3D_PROTO_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* VirtIO-GPU PCI device identifiers (OASIS VirtIO 1.2 Section 4.1.2) */
#define VIRTIO_PCI_VENDOR_ID            0x1AF4u
#define VIRTIO_PCI_DEVICE_GPU_MODERN    0x1050u

/* VirtIO-GPU feature bits (Section 5.7.3) */
#define VIRTIO_GPU_F_VIRGL              (1ULL << 0)
#define VIRTIO_GPU_F_EDID               (1ULL << 1)
#define VIRTIO_GPU_F_RESOURCE_UUID      (1ULL << 2)
#define VIRTIO_GPU_F_RESOURCE_BLOB      (1ULL << 3)
#define VIRTIO_GPU_F_CONTEXT_INIT       (1ULL << 4)

#define VIRTIO_GPU_MAX_SCANOUTS         16u
#define VIRTIO_GPU_FLAG_FENCE           (1u << 0)
#define VIRTIO_GPU_FLAG_INFO_RING_IDX   (1u << 1)

/* VirtIO-GPU controlq & cursorq commands (Section 5.7.6.7) */
enum virtio_gpu_ctrl_type
{
    /* 2D commands */
    VIRTIO_GPU_CMD_GET_DISPLAY_INFO         = 0x0100,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_2D       = 0x0101,
    VIRTIO_GPU_CMD_RESOURCE_UNREF           = 0x0102,
    VIRTIO_GPU_CMD_SET_SCANOUT              = 0x0103,
    VIRTIO_GPU_CMD_RESOURCE_FLUSH           = 0x0104,
    VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D      = 0x0105,
    VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING  = 0x0106,
    VIRTIO_GPU_CMD_RESOURCE_DETACH_BACKING  = 0x0107,
    VIRTIO_GPU_CMD_GET_CAPSET_INFO          = 0x0108,
    VIRTIO_GPU_CMD_GET_CAPSET               = 0x0109,
    VIRTIO_GPU_CMD_GET_EDID                 = 0x010A,
    VIRTIO_GPU_CMD_RESOURCE_ASSIGN_UUID     = 0x010B,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_BLOB     = 0x010C,
    VIRTIO_GPU_CMD_SET_SCANOUT_BLOB         = 0x010D,

    /* 3D commands (VirGL / Venus / gfxstream) */
    VIRTIO_GPU_CMD_CTX_CREATE               = 0x0200,
    VIRTIO_GPU_CMD_CTX_DESTROY              = 0x0201,
    VIRTIO_GPU_CMD_CTX_ATTACH_RESOURCE      = 0x0202,
    VIRTIO_GPU_CMD_CTX_DETACH_RESOURCE      = 0x0203,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_3D       = 0x0204,
    VIRTIO_GPU_CMD_TRANSFER_TO_HOST_3D      = 0x0205,
    VIRTIO_GPU_CMD_TRANSFER_FROM_HOST_3D    = 0x0206,
    VIRTIO_GPU_CMD_SUBMIT_3D                = 0x0207,
    VIRTIO_GPU_CMD_RESOURCE_MAP_BLOB        = 0x0208,
    VIRTIO_GPU_CMD_RESOURCE_UNMAP_BLOB      = 0x0209,

    /* Cursor commands */
    VIRTIO_GPU_CMD_UPDATE_CURSOR            = 0x0300,
    VIRTIO_GPU_CMD_MOVE_CURSOR              = 0x0301,

    /* Success responses */
    VIRTIO_GPU_RESP_OK_NODATA               = 0x1100,
    VIRTIO_GPU_RESP_OK_DISPLAY_INFO         = 0x1101,
    VIRTIO_GPU_RESP_OK_CAPSET_INFO          = 0x1102,
    VIRTIO_GPU_RESP_OK_CAPSET               = 0x1103,
    VIRTIO_GPU_RESP_OK_EDID                 = 0x1104,
    VIRTIO_GPU_RESP_OK_RESOURCE_UUID        = 0x1105,
    VIRTIO_GPU_RESP_OK_MAP_INFO             = 0x1106,

    /* Error responses */
    VIRTIO_GPU_RESP_ERR_UNSPEC              = 0x1200,
    VIRTIO_GPU_RESP_ERR_OUT_OF_MEMORY       = 0x1201,
    VIRTIO_GPU_RESP_ERR_INVALID_SCANOUT_ID  = 0x1202,
    VIRTIO_GPU_RESP_ERR_INVALID_RESOURCE_ID = 0x1203,
    VIRTIO_GPU_RESP_ERR_INVALID_CONTEXT_ID  = 0x1204,
    VIRTIO_GPU_RESP_ERR_INVALID_PARAMETER   = 0x1205
};

enum virtio_gpu_formats
{
    VIRTIO_GPU_FORMAT_B8G8R8A8_UNORM = 1,
    VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM = 2,
    VIRTIO_GPU_FORMAT_A8R8G8B8_UNORM = 3,
    VIRTIO_GPU_FORMAT_X8R8G8B8_UNORM = 4,
    VIRTIO_GPU_FORMAT_R8G8B8A8_UNORM = 67,
    VIRTIO_GPU_FORMAT_X8B8G8R8_UNORM = 68,
    VIRTIO_GPU_FORMAT_A8B8G8R8_UNORM = 121,
    VIRTIO_GPU_FORMAT_R8G8B8X8_UNORM = 134
};

/* Capset identifiers (OASIS VirtIO 1.2 + Mesa Venus/VirGL) */
#define VIRTIO_GPU_CAPSET_VIRGL             1u
#define VIRTIO_GPU_CAPSET_VIRGL2            2u
#define VIRTIO_GPU_CAPSET_GFXSTREAM_VULKAN  3u
#define VIRTIO_GPU_CAPSET_VENUS             4u
#define VIRTIO_GPU_CAPSET_CROSS_DOMAIN      5u

#define VIRTIO_GPU_CONTEXT_INIT_CAPSET_ID_MASK 0x000000FFu

#define VIRTIO_GPU_BLOB_MEM_GUEST           0x0001u
#define VIRTIO_GPU_BLOB_MEM_HOST3D          0x0002u
#define VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST    0x0003u
#define VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE   0x0001u
#define VIRTIO_GPU_BLOB_FLAG_USE_SHAREABLE  0x0002u
#define VIRTIO_GPU_BLOB_FLAG_USE_CROSS_DEV  0x0004u

#pragma pack(push, 1)

typedef struct _VIRTIO_GPU_CTRL_HDR
{
    uint32_t Type;
    uint32_t Flags;
    uint64_t FenceId;
    uint32_t CtxId;
    uint8_t  RingIdx;
    uint8_t  Padding[3];
} VIRTIO_GPU_CTRL_HDR;

typedef struct _VIRTIO_GPU_RECT
{
    uint32_t X;
    uint32_t Y;
    uint32_t Width;
    uint32_t Height;
} VIRTIO_GPU_RECT;

typedef struct _VIRTIO_GPU_BOX
{
    uint32_t X;
    uint32_t Y;
    uint32_t Z;
    uint32_t Width;
    uint32_t Height;
    uint32_t Depth;
} VIRTIO_GPU_BOX;

typedef struct _VIRTIO_GPU_DISPLAY_ONE
{
    VIRTIO_GPU_RECT Rect;
    uint32_t Enabled;
    uint32_t Flags;
} VIRTIO_GPU_DISPLAY_ONE;

typedef struct _VIRTIO_GPU_RESP_DISPLAY_INFO
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_DISPLAY_ONE Pmodes[VIRTIO_GPU_MAX_SCANOUTS];
} VIRTIO_GPU_RESP_DISPLAY_INFO;

typedef struct _VIRTIO_GPU_RESOURCE_CREATE_2D
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t Format;
    uint32_t Width;
    uint32_t Height;
} VIRTIO_GPU_RESOURCE_CREATE_2D;

typedef struct _VIRTIO_GPU_RESOURCE_UNREF
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t Padding;
} VIRTIO_GPU_RESOURCE_UNREF;

typedef struct _VIRTIO_GPU_SET_SCANOUT
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_RECT Rect;
    uint32_t ScanoutId;
    uint32_t ResourceId;
} VIRTIO_GPU_SET_SCANOUT;

typedef struct _VIRTIO_GPU_RESOURCE_FLUSH
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_RECT Rect;
    uint32_t ResourceId;
    uint32_t Padding;
} VIRTIO_GPU_RESOURCE_FLUSH;

typedef struct _VIRTIO_GPU_TRANSFER_TO_HOST_2D
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_RECT Rect;
    uint64_t Offset;
    uint32_t ResourceId;
    uint32_t Padding;
} VIRTIO_GPU_TRANSFER_TO_HOST_2D;

typedef struct _VIRTIO_GPU_MEM_ENTRY
{
    uint64_t Addr;
    uint32_t Length;
    uint32_t Padding;
} VIRTIO_GPU_MEM_ENTRY;

typedef struct _VIRTIO_GPU_RESOURCE_ATTACH_BACKING
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t NrEntries;
} VIRTIO_GPU_RESOURCE_ATTACH_BACKING;

typedef struct _VIRTIO_GPU_ATTACH_BACKING_SINGLE
{
    VIRTIO_GPU_RESOURCE_ATTACH_BACKING Attach;
    VIRTIO_GPU_MEM_ENTRY Entry;
} VIRTIO_GPU_ATTACH_BACKING_SINGLE;

typedef struct _VIRTIO_GPU_GET_CAPSET_INFO
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t CapsetIndex;
    uint32_t Padding;
} VIRTIO_GPU_GET_CAPSET_INFO;

typedef struct _VIRTIO_GPU_RESP_CAPSET_INFO
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t CapsetId;
    uint32_t CapsetMaxVersion;
    uint32_t CapsetMaxSize;
    uint32_t Padding;
} VIRTIO_GPU_RESP_CAPSET_INFO;

typedef struct _VIRTIO_GPU_GET_CAPSET
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t CapsetId;
    uint32_t CapsetVersion;
} VIRTIO_GPU_GET_CAPSET;

typedef struct _VIRTIO_GPU_CTX_CREATE
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t Nlen;
    uint32_t ContextInit;
    char DebugName[64];
} VIRTIO_GPU_CTX_CREATE;

typedef struct _VIRTIO_GPU_CTX_RESOURCE
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t Padding;
} VIRTIO_GPU_CTX_RESOURCE;

typedef struct _VIRTIO_GPU_RESOURCE_CREATE_3D
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t Target;
    uint32_t Format;
    uint32_t Bind;
    uint32_t Width;
    uint32_t Height;
    uint32_t Depth;
    uint32_t ArraySize;
    uint32_t LastLevel;
    uint32_t NrSamples;
    uint32_t Flags;
    uint32_t Padding;
} VIRTIO_GPU_RESOURCE_CREATE_3D;

typedef struct _VIRTIO_GPU_TRANSFER_HOST_3D
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_BOX Box;
    uint64_t Offset;
    uint32_t ResourceId;
    uint32_t Level;
    uint32_t Stride;
    uint32_t LayerStride;
} VIRTIO_GPU_TRANSFER_HOST_3D;

typedef struct _VIRTIO_GPU_CMD_SUBMIT
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t Size;
    uint32_t Padding;
} VIRTIO_GPU_CMD_SUBMIT;

typedef struct _VIRTIO_GPU_RESOURCE_CREATE_BLOB
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    uint32_t ResourceId;
    uint32_t BlobMem;
    uint32_t BlobFlags;
    uint32_t NrEntries;
    uint64_t BlobId;
    uint64_t Size;
} VIRTIO_GPU_RESOURCE_CREATE_BLOB;

typedef struct _VIRTIO_GPU_CURSOR_POS
{
    uint32_t ScanoutId;
    uint32_t X;
    uint32_t Y;
    uint32_t Padding;
} VIRTIO_GPU_CURSOR_POS;

typedef struct _VIRTIO_GPU_UPDATE_CURSOR
{
    VIRTIO_GPU_CTRL_HDR Hdr;
    VIRTIO_GPU_CURSOR_POS Pos;
    uint32_t ResourceId;
    uint32_t HotX;
    uint32_t HotY;
    uint32_t Padding;
} VIRTIO_GPU_UPDATE_CURSOR;

#pragma pack(pop)

/* Negotiated adapter capability state */
typedef struct _VIOGPU3D_CAPS
{
    uint64_t NegotiatedFeatures;
    uint32_t NumScanouts;
    uint32_t NumCapsets;
    uint32_t HasVirgl;
    uint32_t HasVirgl2;
    uint32_t HasVenus;
    uint32_t HasResourceBlob;
    uint32_t HasContextInit;
    uint32_t HasEdid;
    uint32_t NextResourceId;
    uint32_t NextContextId;
    uint64_t NextFenceId;
} VIOGPU3D_CAPS;

/* Portable VirtIO-GPU 2D/3D command builders & state helpers */
void VioGpu3dCapsInit(VIOGPU3D_CAPS *Caps, uint64_t HostFeatures, uint32_t NumScanouts, uint32_t NumCapsets);
void VioGpu3dCapsRecordCapset(VIOGPU3D_CAPS *Caps, const VIRTIO_GPU_RESP_CAPSET_INFO *Info);
uint32_t VioGpu3dAllocResourceId(VIOGPU3D_CAPS *Caps);
uint32_t VioGpu3dAllocContextId(VIOGPU3D_CAPS *Caps);
uint64_t VioGpu3dAllocFenceId(VIOGPU3D_CAPS *Caps);

int VioGpu3dBuildCreate2D(
    VIRTIO_GPU_RESOURCE_CREATE_2D *Cmd,
    uint32_t ResourceId,
    uint32_t Format,
    uint32_t Width,
    uint32_t Height);

int VioGpu3dBuildSetScanout(
    VIRTIO_GPU_SET_SCANOUT *Cmd,
    uint32_t ScanoutId,
    uint32_t ResourceId,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height);

int VioGpu3dBuildTransfer2D(
    VIRTIO_GPU_TRANSFER_TO_HOST_2D *Cmd,
    uint32_t ResourceId,
    uint32_t SurfaceWidth,
    uint32_t SurfaceHeight,
    uint32_t SurfacePitch,
    uint32_t BytesPerPixel,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height);

int VioGpu3dBuildFlush(
    VIRTIO_GPU_RESOURCE_FLUSH *Cmd,
    uint32_t ResourceId,
    uint32_t SurfaceWidth,
    uint32_t SurfaceHeight,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height);

int VioGpu3dBuildCtxCreate(
    VIRTIO_GPU_CTX_CREATE *Cmd,
    uint32_t CtxId,
    uint32_t CapsetId,
    const char *DebugName);

int VioGpu3dBuildCreate3D(
    VIRTIO_GPU_RESOURCE_CREATE_3D *Cmd,
    uint32_t ResourceId,
    uint32_t Target,
    uint32_t Format,
    uint32_t Bind,
    uint32_t Width,
    uint32_t Height,
    uint32_t Depth);

int VioGpu3dBuildSubmit3D(
    VIRTIO_GPU_CMD_SUBMIT *Cmd,
    uint32_t CtxId,
    uint64_t FenceId,
    uint32_t PayloadBytes);

int VioGpu3dBuildCreateBlob(
    VIRTIO_GPU_RESOURCE_CREATE_BLOB *Cmd,
    uint32_t CtxId,
    uint32_t ResourceId,
    uint32_t BlobMem,
    uint32_t BlobFlags,
    uint64_t BlobId,
    uint64_t Size,
    uint32_t NrEntries);

int VioGpu3dBuildGetDisplayInfo(VIRTIO_GPU_CTRL_HDR *Cmd);

int VioGpu3dBuildAttachBackingSingle(
    VIRTIO_GPU_ATTACH_BACKING_SINGLE *Cmd,
    uint32_t ResourceId,
    uint64_t PhysAddr,
    uint32_t Length);

int VioGpu3dBuildResourceUnref(
    VIRTIO_GPU_RESOURCE_UNREF *Cmd,
    uint32_t ResourceId);

int VioGpu3dExtractDisplayMode(
    const VIRTIO_GPU_RESP_DISPLAY_INFO *Resp,
    uint32_t ScanoutId,
    uint32_t *WidthOut,
    uint32_t *HeightOut);

int VioGpu3dValidateResponse(const VIRTIO_GPU_CTRL_HDR *Resp, uint32_t ExpectedType);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_VIOGPU3D_PROTO_H */
