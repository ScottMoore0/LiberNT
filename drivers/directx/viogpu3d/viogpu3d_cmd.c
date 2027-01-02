/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Portable VirtIO-GPU 2D/3D (VirGL/Venus) command builders and validators
 */

#include "viogpu3d_proto.h"
#include <string.h>

#define VIOGPU3D_MAX_SUBMIT_BYTES (4u * 1024u * 1024u)

static void
VioGpu3dZero(void *Ptr, size_t Size)
{
    memset(Ptr, 0, Size);
}

static int
VioGpu3dClampRect(
    uint32_t SurfaceWidth,
    uint32_t SurfaceHeight,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height,
    VIRTIO_GPU_RECT *Out)
{
    uint64_t Right;
    uint64_t Bottom;

    if (Out == NULL || SurfaceWidth == 0 || SurfaceHeight == 0)
        return 0;
    if (Width == 0 || Height == 0 || X >= SurfaceWidth || Y >= SurfaceHeight)
        return 0;

    Right = (uint64_t)X + Width;
    Bottom = (uint64_t)Y + Height;
    if (Right > SurfaceWidth)
        Right = SurfaceWidth;
    if (Bottom > SurfaceHeight)
        Bottom = SurfaceHeight;

    Out->X = X;
    Out->Y = Y;
    Out->Width = (uint32_t)(Right - X);
    Out->Height = (uint32_t)(Bottom - Y);
    return (Out->Width != 0 && Out->Height != 0) ? 1 : 0;
}

void
VioGpu3dCapsInit(
    VIOGPU3D_CAPS *Caps,
    uint64_t HostFeatures,
    uint32_t NumScanouts,
    uint32_t NumCapsets)
{
    uint64_t Supported;

    if (Caps == NULL)
        return;

    VioGpu3dZero(Caps, sizeof(*Caps));
    Supported = VIRTIO_GPU_F_VIRGL |
                VIRTIO_GPU_F_EDID |
                VIRTIO_GPU_F_RESOURCE_UUID |
                VIRTIO_GPU_F_RESOURCE_BLOB |
                VIRTIO_GPU_F_CONTEXT_INIT;

    Caps->NegotiatedFeatures = HostFeatures & Supported;
    Caps->NumScanouts = (NumScanouts > VIRTIO_GPU_MAX_SCANOUTS) ? VIRTIO_GPU_MAX_SCANOUTS : NumScanouts;
    Caps->NumCapsets = NumCapsets;
    Caps->HasVirgl = (Caps->NegotiatedFeatures & VIRTIO_GPU_F_VIRGL) ? 1u : 0u;
    Caps->HasEdid = (Caps->NegotiatedFeatures & VIRTIO_GPU_F_EDID) ? 1u : 0u;
    Caps->HasResourceBlob = (Caps->NegotiatedFeatures & VIRTIO_GPU_F_RESOURCE_BLOB) ? 1u : 0u;
    Caps->HasContextInit = (Caps->NegotiatedFeatures & VIRTIO_GPU_F_CONTEXT_INIT) ? 1u : 0u;
    Caps->NextResourceId = 1u;
    Caps->NextContextId = 1u;
    Caps->NextFenceId = 1ULL;
}

void
VioGpu3dCapsRecordCapset(
    VIOGPU3D_CAPS *Caps,
    const VIRTIO_GPU_RESP_CAPSET_INFO *Info)
{
    if (Caps == NULL || Info == NULL)
        return;
    if (Info->Hdr.Type != VIRTIO_GPU_RESP_OK_CAPSET_INFO)
        return;

    if (Info->CapsetId == VIRTIO_GPU_CAPSET_VIRGL)
        Caps->HasVirgl = 1u;
    else if (Info->CapsetId == VIRTIO_GPU_CAPSET_VIRGL2)
        Caps->HasVirgl2 = 1u;
    else if (Info->CapsetId == VIRTIO_GPU_CAPSET_VENUS)
        Caps->HasVenus = 1u;
}

uint32_t
VioGpu3dAllocResourceId(VIOGPU3D_CAPS *Caps)
{
    uint32_t Id;

    if (Caps == NULL)
        return 0;
    Id = Caps->NextResourceId++;
    if (Caps->NextResourceId == 0)
        Caps->NextResourceId = 1u;
    return Id;
}

uint32_t
VioGpu3dAllocContextId(VIOGPU3D_CAPS *Caps)
{
    uint32_t Id;

    if (Caps == NULL)
        return 0;
    Id = Caps->NextContextId++;
    if (Caps->NextContextId == 0)
        Caps->NextContextId = 1u;
    return Id;
}

uint64_t
VioGpu3dAllocFenceId(VIOGPU3D_CAPS *Caps)
{
    uint64_t Id;

    if (Caps == NULL)
        return 0;
    Id = Caps->NextFenceId++;
    if (Caps->NextFenceId == 0)
        Caps->NextFenceId = 1ULL;
    return Id;
}

int
VioGpu3dBuildCreate2D(
    VIRTIO_GPU_RESOURCE_CREATE_2D *Cmd,
    uint32_t ResourceId,
    uint32_t Format,
    uint32_t Width,
    uint32_t Height)
{
    if (Cmd == NULL || ResourceId == 0 || Width == 0 || Height == 0 || Width > 16384u || Height > 16384u)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_CREATE_2D;
    Cmd->ResourceId = ResourceId;
    Cmd->Format = Format;
    Cmd->Width = Width;
    Cmd->Height = Height;
    return 1;
}

int
VioGpu3dBuildSetScanout(
    VIRTIO_GPU_SET_SCANOUT *Cmd,
    uint32_t ScanoutId,
    uint32_t ResourceId,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height)
{
    if (Cmd == NULL || ScanoutId >= VIRTIO_GPU_MAX_SCANOUTS)
        return 0;
    if (ResourceId != 0 && (Width == 0 || Height == 0))
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_SET_SCANOUT;
    Cmd->ScanoutId = ScanoutId;
    Cmd->ResourceId = ResourceId;
    Cmd->Rect.X = X;
    Cmd->Rect.Y = Y;
    Cmd->Rect.Width = Width;
    Cmd->Rect.Height = Height;
    return 1;
}

int
VioGpu3dBuildTransfer2D(
    VIRTIO_GPU_TRANSFER_TO_HOST_2D *Cmd,
    uint32_t ResourceId,
    uint32_t SurfaceWidth,
    uint32_t SurfaceHeight,
    uint32_t SurfacePitch,
    uint32_t BytesPerPixel,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height)
{
    VIRTIO_GPU_RECT Clamped;

    if (Cmd == NULL || ResourceId == 0 || SurfacePitch == 0 || BytesPerPixel == 0)
        return 0;
    if (!VioGpu3dClampRect(SurfaceWidth, SurfaceHeight, X, Y, Width, Height, &Clamped))
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D;
    Cmd->ResourceId = ResourceId;
    Cmd->Rect = Clamped;
    Cmd->Offset = (uint64_t)Clamped.Y * SurfacePitch + (uint64_t)Clamped.X * BytesPerPixel;
    return 1;
}

int
VioGpu3dBuildFlush(
    VIRTIO_GPU_RESOURCE_FLUSH *Cmd,
    uint32_t ResourceId,
    uint32_t SurfaceWidth,
    uint32_t SurfaceHeight,
    uint32_t X,
    uint32_t Y,
    uint32_t Width,
    uint32_t Height)
{
    VIRTIO_GPU_RECT Clamped;

    if (Cmd == NULL || ResourceId == 0)
        return 0;
    if (!VioGpu3dClampRect(SurfaceWidth, SurfaceHeight, X, Y, Width, Height, &Clamped))
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_FLUSH;
    Cmd->ResourceId = ResourceId;
    Cmd->Rect = Clamped;
    return 1;
}

int
VioGpu3dBuildCtxCreate(
    VIRTIO_GPU_CTX_CREATE *Cmd,
    uint32_t CtxId,
    uint32_t CapsetId,
    const char *DebugName)
{
    size_t Len;

    if (Cmd == NULL || CtxId == 0)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_CTX_CREATE;
    Cmd->Hdr.CtxId = CtxId;
    Cmd->ContextInit = CapsetId & VIRTIO_GPU_CONTEXT_INIT_CAPSET_ID_MASK;

    if (DebugName != NULL)
    {
        Len = strlen(DebugName);
        if (Len > sizeof(Cmd->DebugName))
            Len = sizeof(Cmd->DebugName);
        memcpy(Cmd->DebugName, DebugName, Len);
        Cmd->Nlen = (uint32_t)Len;
    }
    return 1;
}

int
VioGpu3dBuildCreate3D(
    VIRTIO_GPU_RESOURCE_CREATE_3D *Cmd,
    uint32_t ResourceId,
    uint32_t Target,
    uint32_t Format,
    uint32_t Bind,
    uint32_t Width,
    uint32_t Height,
    uint32_t Depth)
{
    if (Cmd == NULL || ResourceId == 0 || Width == 0 || Height == 0 || Depth == 0)
        return 0;
    if (Width > 16384u || Height > 16384u || Depth > 2048u)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_CREATE_3D;
    Cmd->ResourceId = ResourceId;
    Cmd->Target = Target;
    Cmd->Format = Format;
    Cmd->Bind = Bind;
    Cmd->Width = Width;
    Cmd->Height = Height;
    Cmd->Depth = Depth;
    Cmd->ArraySize = 1u;
    Cmd->LastLevel = 0u;
    Cmd->NrSamples = 0u;
    return 1;
}

int
VioGpu3dBuildSubmit3D(
    VIRTIO_GPU_CMD_SUBMIT *Cmd,
    uint32_t CtxId,
    uint64_t FenceId,
    uint32_t PayloadBytes)
{
    if (Cmd == NULL || CtxId == 0 || PayloadBytes == 0 || (PayloadBytes & 3u) != 0)
        return 0;
    if (PayloadBytes > VIOGPU3D_MAX_SUBMIT_BYTES)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_SUBMIT_3D;
    Cmd->Hdr.CtxId = CtxId;
    if (FenceId != 0)
    {
        Cmd->Hdr.Flags = VIRTIO_GPU_FLAG_FENCE;
        Cmd->Hdr.FenceId = FenceId;
    }
    Cmd->Size = PayloadBytes;
    return 1;
}

int
VioGpu3dBuildCreateBlob(
    VIRTIO_GPU_RESOURCE_CREATE_BLOB *Cmd,
    uint32_t CtxId,
    uint32_t ResourceId,
    uint32_t BlobMem,
    uint32_t BlobFlags,
    uint64_t BlobId,
    uint64_t Size,
    uint32_t NrEntries)
{
    if (Cmd == NULL || ResourceId == 0 || Size == 0)
        return 0;
    if (BlobMem < VIRTIO_GPU_BLOB_MEM_GUEST || BlobMem > VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_CREATE_BLOB;
    Cmd->Hdr.CtxId = CtxId;
    Cmd->ResourceId = ResourceId;
    Cmd->BlobMem = BlobMem;
    Cmd->BlobFlags = BlobFlags;
    Cmd->BlobId = BlobId;
    Cmd->Size = Size;
    Cmd->NrEntries = NrEntries;
    return 1;
}

int
VioGpu3dBuildGetDisplayInfo(VIRTIO_GPU_CTRL_HDR *Cmd)
{
    if (Cmd == NULL)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Type = VIRTIO_GPU_CMD_GET_DISPLAY_INFO;
    return 1;
}

int
VioGpu3dBuildAttachBackingSingle(
    VIRTIO_GPU_ATTACH_BACKING_SINGLE *Cmd,
    uint32_t ResourceId,
    uint64_t PhysAddr,
    uint32_t Length)
{
    if (Cmd == NULL || ResourceId == 0 || PhysAddr == 0 || Length == 0)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Attach.Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING;
    Cmd->Attach.ResourceId = ResourceId;
    Cmd->Attach.NrEntries = 1u;
    Cmd->Entry.Addr = PhysAddr;
    Cmd->Entry.Length = Length;
    return 1;
}

int
VioGpu3dBuildResourceUnref(
    VIRTIO_GPU_RESOURCE_UNREF *Cmd,
    uint32_t ResourceId)
{
    if (Cmd == NULL || ResourceId == 0)
        return 0;

    VioGpu3dZero(Cmd, sizeof(*Cmd));
    Cmd->Hdr.Type = VIRTIO_GPU_CMD_RESOURCE_UNREF;
    Cmd->ResourceId = ResourceId;
    return 1;
}

int
VioGpu3dExtractDisplayMode(
    const VIRTIO_GPU_RESP_DISPLAY_INFO *Resp,
    uint32_t ScanoutId,
    uint32_t *WidthOut,
    uint32_t *HeightOut)
{
    const VIRTIO_GPU_DISPLAY_ONE *Mode;

    if (Resp == NULL || WidthOut == NULL || HeightOut == NULL)
        return 0;
    if (ScanoutId >= VIRTIO_GPU_MAX_SCANOUTS)
        return 0;
    if (Resp->Hdr.Type != VIRTIO_GPU_RESP_OK_DISPLAY_INFO)
        return 0;

    Mode = &Resp->Pmodes[ScanoutId];
    if (!Mode->Enabled || Mode->Rect.Width == 0 || Mode->Rect.Height == 0)
        return 0;
    if (Mode->Rect.Width > 16384u || Mode->Rect.Height > 16384u)
        return 0;

    *WidthOut = Mode->Rect.Width;
    *HeightOut = Mode->Rect.Height;
    return 1;
}

int
VioGpu3dValidateResponse(
    const VIRTIO_GPU_CTRL_HDR *Resp,
    uint32_t ExpectedType)
{
    if (Resp == NULL)
        return 0;
    if (Resp->Type >= VIRTIO_GPU_RESP_ERR_UNSPEC)
        return 0;
    if (ExpectedType != 0 && Resp->Type != ExpectedType)
        return 0;
    return (Resp->Type >= VIRTIO_GPU_RESP_OK_NODATA && Resp->Type <= VIRTIO_GPU_RESP_OK_MAP_INFO) ? 1 : 0;
}
