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

static int FindFreeResourceSlot(const VIOGPU3D_UMD_BRIDGE *Bridge)
{
    uint32_t i;
    for (i = 0; i < VIOGPU3D_MAX_ACTIVE_RESOURCES; ++i)
    {
        if (!Bridge->Resources[i].Active)
            return (int)i;
    }
    return -1;
}

static int FindResourceSlot(const VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t ResourceId)
{
    uint32_t i;
    if (ResourceId == 0U)
        return -1;
    for (i = 0; i < VIOGPU3D_MAX_ACTIVE_RESOURCES; ++i)
    {
        if (Bridge->Resources[i].Active && Bridge->Resources[i].ResourceId == ResourceId)
            return (int)i;
    }
    return -1;
}

static uint32_t ComputeCapsetMask(const VIOGPU3D_CAPS *Caps)
{
    uint32_t Mask = 0U;
    if (!Caps)
        return 0U;
    if (Caps->NegotiatedFeatures & VIRTIO_GPU_F_VIRGL)
        Mask |= (1U << VIRTIO_GPU_CAPSET_VIRGL) | (1U << VIRTIO_GPU_CAPSET_VIRGL2);
    if (Caps->NegotiatedFeatures & VIRTIO_GPU_F_CONTEXT_INIT)
    {
        Mask |= (1U << VIRTIO_GPU_CAPSET_GFXSTREAM_VULKAN) |
                (1U << VIRTIO_GPU_CAPSET_VENUS) |
                (1U << VIRTIO_GPU_CAPSET_CROSS_DOMAIN);
    }
    return Mask;
}

static int IsCapsetAllowed(const VIOGPU3D_CAPS *Caps, uint32_t CapsetId)
{
    if (!Caps || CapsetId < VIRTIO_GPU_CAPSET_VIRGL || CapsetId > VIRTIO_GPU_CAPSET_CROSS_DOMAIN)
        return 0;
    return (ComputeCapsetMask(Caps) & (1U << CapsetId)) != 0U ? 1 : 0;
}

int VioGpu3dBridgeQueryCaps(const VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_QUERY_CAPS *Req)
{
    uint32_t i;
    uint32_t ActiveCtx = 0U;

    if (!Bridge || !Bridge->Caps || !Req)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC ||
        Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_QUERY_CAPS)
        return 0;

    for (i = 0; i < VIOGPU3D_MAX_ACTIVE_CTX; ++i)
    {
        if (Bridge->ActiveCtxIds[i] != 0U)
            ActiveCtx++;
    }

    Req->NegotiatedFeatures = Bridge->Caps->NegotiatedFeatures;
    Req->NumCapsets = Bridge->Caps->NumCapsets;
    Req->SupportedCapsetMask = ComputeCapsetMask(Bridge->Caps);
    Req->MaxSubmitBytes = VIOGPU3D_MAX_SUBMIT_BYTES;
    Req->ActiveCtxCount = ActiveCtx;
    Req->ActiveResourceCount = Bridge->ActiveResourceCount;
    Req->PendingFenceCount = Bridge->PendingFenceCount;
    Req->CompletedFenceId = Bridge->CompletedFenceId;
    Req->ResidentBytes = Bridge->ResidentBytes;
    Req->Hdr.Status = 0U;
    return 1;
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
    if (!IsCapsetAllowed(Bridge->Caps, Req->CapsetId))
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

static void ReleaseResourceSlot(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t Slot)
{
    VIOGPU3D_TRACKED_RESOURCE *Res = &Bridge->Resources[Slot];
    if (!Res->Active)
        return;
    if (Res->Resident)
    {
        if (Bridge->ResidentBytes >= Res->SizeBytes)
            Bridge->ResidentBytes -= Res->SizeBytes;
        else
            Bridge->ResidentBytes = 0ULL;
    }
    memset(Res, 0, sizeof(*Res));
    if (Bridge->ActiveResourceCount > 0U)
        Bridge->ActiveResourceCount--;
}

int VioGpu3dBridgeDestroyCtx(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId)
{
    int Slot;
    uint32_t i;

    if (!Bridge || CtxId == 0U)
        return 0;
    Slot = FindCtxSlot(Bridge, CtxId);
    if (Slot < 0)
        return 0;

    for (i = 0; i < VIOGPU3D_MAX_ACTIVE_RESOURCES; ++i)
    {
        if (Bridge->Resources[i].Active && Bridge->Resources[i].CtxId == CtxId)
            ReleaseResourceSlot(Bridge, i);
    }

    Bridge->ActiveCtxIds[Slot] = 0U;
    return 1;
}

int VioGpu3dBridgeCreateResource3D(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_RES_3D *Req,
                                   VIRTIO_GPU_RESOURCE_CREATE_3D *GpuCmdOut)
{
    int Slot;
    uint32_t ResourceId;
    uint64_t SizeBytes;

    if (!Bridge || !Bridge->Caps || !Req || !GpuCmdOut)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC ||
        Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_CREATE_RESOURCE_3D)
        return 0;
    if ((Bridge->Caps->NegotiatedFeatures & VIRTIO_GPU_F_VIRGL) == 0ULL)
        return 0;
    if (Req->CtxId == 0U || FindCtxSlot(Bridge, Req->CtxId) < 0)
        return 0;

    Slot = FindFreeResourceSlot(Bridge);
    if (Slot < 0)
        return 0;

    ResourceId = Bridge->Caps->NextResourceId;
    if (ResourceId == 0U)
        ResourceId = 1U;
    if (!VioGpu3dBuildCreate3D(GpuCmdOut, ResourceId, Req->Target, Req->Format,
                               Req->Bind, Req->Width, Req->Height, Req->Depth))
        return 0;

    ResourceId = VioGpu3dAllocResourceId(Bridge->Caps);
    GpuCmdOut->ResourceId = ResourceId;
    SizeBytes = Req->SizeBytes;
    if (SizeBytes == 0ULL)
        SizeBytes = (uint64_t)Req->Width * (uint64_t)Req->Height * (uint64_t)Req->Depth * 4ULL;

    Bridge->Resources[Slot].Active = 1U;
    Bridge->Resources[Slot].ResourceId = ResourceId;
    Bridge->Resources[Slot].CtxId = Req->CtxId;
    Bridge->Resources[Slot].IsBlob = 0U;
    Bridge->Resources[Slot].Resident = 1U;
    Bridge->Resources[Slot].SizeBytes = SizeBytes;
    Bridge->ActiveResourceCount++;
    Bridge->ResidentBytes += SizeBytes;

    Req->OutResourceId = ResourceId;
    Req->SizeBytes = SizeBytes;
    Req->Hdr.Status = 0U;
    return 1;
}

int VioGpu3dBridgeCreateBlob(VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_CREATE_BLOB *Req,
                             VIRTIO_GPU_RESOURCE_CREATE_BLOB *GpuCmdOut)
{
    int Slot;
    uint32_t ResourceId;

    if (!Bridge || !Bridge->Caps || !Req || !GpuCmdOut)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC ||
        Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_CREATE_BLOB)
        return 0;
    if ((Bridge->Caps->NegotiatedFeatures & VIRTIO_GPU_F_RESOURCE_BLOB) == 0ULL)
        return 0;
    if (Req->CtxId == 0U || FindCtxSlot(Bridge, Req->CtxId) < 0)
        return 0;

    Slot = FindFreeResourceSlot(Bridge);
    if (Slot < 0)
        return 0;

    ResourceId = Bridge->Caps->NextResourceId;
    if (ResourceId == 0U)
        ResourceId = 1U;
    if (!VioGpu3dBuildCreateBlob(GpuCmdOut, Req->CtxId, ResourceId, Req->BlobMem,
                                 Req->BlobFlags, Req->BlobId, Req->SizeBytes, Req->NrEntries))
        return 0;

    ResourceId = VioGpu3dAllocResourceId(Bridge->Caps);
    GpuCmdOut->ResourceId = ResourceId;

    Bridge->Resources[Slot].Active = 1U;
    Bridge->Resources[Slot].ResourceId = ResourceId;
    Bridge->Resources[Slot].CtxId = Req->CtxId;
    Bridge->Resources[Slot].IsBlob = 1U;
    Bridge->Resources[Slot].Resident = 1U;
    Bridge->Resources[Slot].SizeBytes = Req->SizeBytes;
    Bridge->ActiveResourceCount++;
    Bridge->ResidentBytes += Req->SizeBytes;

    Req->OutResourceId = ResourceId;
    Req->Hdr.Status = 0U;
    return 1;
}

int VioGpu3dBridgeDestroyResource(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t CtxId, uint32_t ResourceId)
{
    int Slot;

    if (!Bridge || CtxId == 0U || ResourceId == 0U)
        return 0;
    Slot = FindResourceSlot(Bridge, ResourceId);
    if (Slot < 0 || Bridge->Resources[Slot].CtxId != CtxId)
        return 0;

    ReleaseResourceSlot(Bridge, (uint32_t)Slot);
    return 1;
}

int VioGpu3dBridgeSetResourceResidency(VIOGPU3D_UMD_BRIDGE *Bridge, uint32_t ResourceId, uint32_t Resident)
{
    int Slot;
    VIOGPU3D_TRACKED_RESOURCE *Res;
    uint32_t NewState;

    if (!Bridge || ResourceId == 0U)
        return 0;
    Slot = FindResourceSlot(Bridge, ResourceId);
    if (Slot < 0)
        return 0;

    Res = &Bridge->Resources[Slot];
    NewState = Resident ? 1U : 0U;
    if (Res->Resident == NewState)
        return 1;

    if (NewState)
    {
        Res->Resident = 1U;
        Bridge->ResidentBytes += Res->SizeBytes;
    }
    else
    {
        Res->Resident = 0U;
        if (Bridge->ResidentBytes >= Res->SizeBytes)
            Bridge->ResidentBytes -= Res->SizeBytes;
        else
            Bridge->ResidentBytes = 0ULL;
    }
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
        if (Len >= WordCount - Pos)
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
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC ||
        Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_SUBMIT_3D)
        return 0;
    if (Req->CtxId == 0U || FindCtxSlot(Bridge, Req->CtxId) < 0)
        return 0;
    if (WordCount == 0U || WordCount > (VIOGPU3D_MAX_SUBMIT_BYTES / 4U))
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

int VioGpu3dBridgeWaitFence(const VIOGPU3D_UMD_BRIDGE *Bridge, VIOGPU3D_ESCAPE_WAIT_FENCE *Req)
{
    if (!Bridge || !Req || Req->FenceId == 0ULL)
        return 0;
    if (Req->Hdr.Magic != VIOGPU3D_ESCAPE_MAGIC ||
        Req->Hdr.Version != VIOGPU3D_ESCAPE_VERSION ||
        Req->Hdr.Op != VIOGPU3D_ESC_WAIT_FENCE)
        return 0;

    Req->OutCurrentFenceId = Bridge->CompletedFenceId;
    Req->OutCompleted = (Bridge->CompletedFenceId >= Req->FenceId) ? 1U : 0U;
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

int VioGpu3dBridgeDispatchEscape(VIOGPU3D_UMD_BRIDGE *Bridge, void *Data, size_t DataSize,
                                 VIRTIO_GPU_CTX_CREATE *OptCtxOut,
                                 VIRTIO_GPU_CMD_SUBMIT *OptSubmitOut,
                                 uint32_t *OutGpuCmdType)
{
    VIOGPU3D_ESCAPE_HDR *Hdr;
    VIRTIO_GPU_CTX_CREATE LocalCtx;
    VIRTIO_GPU_RESOURCE_CREATE_3D LocalRes3d;
    VIRTIO_GPU_RESOURCE_CREATE_BLOB LocalBlob;
    VIRTIO_GPU_CMD_SUBMIT LocalSubmit;

    if (OutGpuCmdType)
        *OutGpuCmdType = 0U;
    if (!Bridge || !Data || DataSize < sizeof(VIOGPU3D_ESCAPE_HDR))
        return 0;

    Hdr = (VIOGPU3D_ESCAPE_HDR *)Data;
    if (Hdr->Magic != VIOGPU3D_ESCAPE_MAGIC)
        return -1;
    if (Hdr->Version != VIOGPU3D_ESCAPE_VERSION)
        return 0;

    switch (Hdr->Op)
    {
        case VIOGPU3D_ESC_QUERY_CAPS:
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_QUERY_CAPS))
                return 0;
            return VioGpu3dBridgeQueryCaps(Bridge, (VIOGPU3D_ESCAPE_QUERY_CAPS *)Data);

        case VIOGPU3D_ESC_CREATE_CONTEXT:
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_CREATE_CTX))
                return 0;
            if (!VioGpu3dBridgeCreateCtx(Bridge, (VIOGPU3D_ESCAPE_CREATE_CTX *)Data,
                                         OptCtxOut ? OptCtxOut : &LocalCtx))
                return 0;
            if (OutGpuCmdType)
                *OutGpuCmdType = VIRTIO_GPU_CMD_CTX_CREATE;
            return 1;

        case VIOGPU3D_ESC_DESTROY_CONTEXT:
        {
            VIOGPU3D_ESCAPE_DESTROY_CTX *Req = (VIOGPU3D_ESCAPE_DESTROY_CTX *)Data;
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_DESTROY_CTX))
                return 0;
            if (!VioGpu3dBridgeDestroyCtx(Bridge, Req->CtxId))
                return 0;
            Req->Hdr.Status = 0U;
            return 1;
        }

        case VIOGPU3D_ESC_CREATE_RESOURCE_3D:
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_CREATE_RES_3D))
                return 0;
            return VioGpu3dBridgeCreateResource3D(Bridge, (VIOGPU3D_ESCAPE_CREATE_RES_3D *)Data, &LocalRes3d);

        case VIOGPU3D_ESC_CREATE_BLOB:
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_CREATE_BLOB))
                return 0;
            return VioGpu3dBridgeCreateBlob(Bridge, (VIOGPU3D_ESCAPE_CREATE_BLOB *)Data, &LocalBlob);

        case VIOGPU3D_ESC_SUBMIT_3D:
        {
            VIOGPU3D_ESCAPE_SUBMIT_3D *Req = (VIOGPU3D_ESCAPE_SUBMIT_3D *)Data;
            size_t TailBytes;
            const uint32_t *Words;

            if (DataSize < sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D))
                return 0;
            TailBytes = DataSize - sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D);
            if (Req->PayloadBytes == 0U || (Req->PayloadBytes & 3U) != 0U || (size_t)Req->PayloadBytes > TailBytes)
                return 0;
            Words = (const uint32_t *)((const uint8_t *)Data + sizeof(VIOGPU3D_ESCAPE_SUBMIT_3D));
            if (!VioGpu3dBridgeSubmit3D(Bridge, Req, Words, Req->PayloadBytes / 4U,
                                        OptSubmitOut ? OptSubmitOut : &LocalSubmit))
                return 0;
            if (OutGpuCmdType)
                *OutGpuCmdType = VIRTIO_GPU_CMD_SUBMIT_3D;
            return 1;
        }

        case VIOGPU3D_ESC_WAIT_FENCE:
            if (DataSize < sizeof(VIOGPU3D_ESCAPE_WAIT_FENCE))
                return 0;
            return VioGpu3dBridgeWaitFence(Bridge, (VIOGPU3D_ESCAPE_WAIT_FENCE *)Data);

        default:
            return 0;
    }
}
