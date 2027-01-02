/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 1.2 2D/3D (VirGL/Venus) protocol and framing tests
 */

#include <hostcheck.h>
#include <string.h>
#include "viogpu3d_proto.h"

#define CHECK(expr) HOST_CHECK(expr)

static void
TestStructSizes(void)
{
    CHECK(sizeof(VIRTIO_GPU_CTRL_HDR) == 24);
    CHECK(sizeof(VIRTIO_GPU_RECT) == 16);
    CHECK(sizeof(VIRTIO_GPU_BOX) == 24);
    CHECK(sizeof(VIRTIO_GPU_RESOURCE_CREATE_2D) == 40);
    CHECK(sizeof(VIRTIO_GPU_SET_SCANOUT) == 48);
    CHECK(sizeof(VIRTIO_GPU_TRANSFER_TO_HOST_2D) == 56);
    CHECK(sizeof(VIRTIO_GPU_RESOURCE_FLUSH) == 48);
    CHECK(sizeof(VIRTIO_GPU_CTX_CREATE) == 96);
    CHECK(sizeof(VIRTIO_GPU_RESOURCE_CREATE_3D) == 72);
    CHECK(sizeof(VIRTIO_GPU_TRANSFER_HOST_3D) == 72);
    CHECK(sizeof(VIRTIO_GPU_CMD_SUBMIT) == 32);
    CHECK(sizeof(VIRTIO_GPU_RESOURCE_CREATE_BLOB) == 56);
}

static void
TestCapsAndAllocators(void)
{
    VIOGPU3D_CAPS Caps;
    VIRTIO_GPU_RESP_CAPSET_INFO Info;

    VioGpu3dCapsInit(&Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_EDID | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT | (1ULL << 60),
                     32,
                     3);
    CHECK(Caps.NumScanouts == VIRTIO_GPU_MAX_SCANOUTS);
    CHECK(Caps.HasVirgl == 1);
    CHECK(Caps.HasEdid == 1);
    CHECK(Caps.HasResourceBlob == 1);
    CHECK(Caps.HasContextInit == 1);
    CHECK((Caps.NegotiatedFeatures & (1ULL << 60)) == 0);

    memset(&Info, 0, sizeof(Info));
    Info.Hdr.Type = VIRTIO_GPU_RESP_OK_CAPSET_INFO;
    Info.CapsetId = VIRTIO_GPU_CAPSET_VIRGL2;
    VioGpu3dCapsRecordCapset(&Caps, &Info);
    Info.CapsetId = VIRTIO_GPU_CAPSET_VENUS;
    VioGpu3dCapsRecordCapset(&Caps, &Info);
    CHECK(Caps.HasVirgl2 == 1);
    CHECK(Caps.HasVenus == 1);

    CHECK(VioGpu3dAllocResourceId(&Caps) == 1);
    CHECK(VioGpu3dAllocResourceId(&Caps) == 2);
    CHECK(VioGpu3dAllocContextId(&Caps) == 1);
    CHECK(VioGpu3dAllocFenceId(&Caps) == 1);
}

static void
TestCommands2DAnd3D(void)
{
    VIRTIO_GPU_RESOURCE_CREATE_2D C2d;
    VIRTIO_GPU_SET_SCANOUT Scanout;
    VIRTIO_GPU_TRANSFER_TO_HOST_2D Xfer;
    VIRTIO_GPU_RESOURCE_FLUSH Flush;
    VIRTIO_GPU_CTX_CREATE Ctx;
    VIRTIO_GPU_RESOURCE_CREATE_3D C3d;
    VIRTIO_GPU_CMD_SUBMIT Sub;
    VIRTIO_GPU_RESOURCE_CREATE_BLOB Blob;
    VIRTIO_GPU_CTRL_HDR Resp;

    CHECK(VioGpu3dBuildCreate2D(&C2d, 1, VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM, 1920, 1080));
    CHECK(C2d.Hdr.Type == VIRTIO_GPU_CMD_RESOURCE_CREATE_2D);
    CHECK(!VioGpu3dBuildCreate2D(&C2d, 0, VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM, 1920, 1080));
    CHECK(!VioGpu3dBuildCreate2D(&C2d, 1, VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM, 0, 1080));

    CHECK(VioGpu3dBuildSetScanout(&Scanout, 0, 1, 0, 0, 1920, 1080));
    CHECK(!VioGpu3dBuildSetScanout(&Scanout, VIRTIO_GPU_MAX_SCANOUTS, 1, 0, 0, 1920, 1080));

    /* Dirty rect partially outside surface is safely clamped */
    CHECK(VioGpu3dBuildTransfer2D(&Xfer, 1, 1280, 720, 1280 * 4, 4, 1200, 700, 200, 100));
    CHECK(Xfer.Rect.X == 1200 && Xfer.Rect.Y == 700);
    CHECK(Xfer.Rect.Width == 80 && Xfer.Rect.Height == 20);
    CHECK(Xfer.Offset == (uint64_t)700 * 1280 * 4 + (uint64_t)1200 * 4);
    CHECK(!VioGpu3dBuildTransfer2D(&Xfer, 1, 1280, 720, 1280 * 4, 4, 1280, 0, 10, 10));

    CHECK(VioGpu3dBuildFlush(&Flush, 1, 1280, 720, 100, 100, 50, 50));
    CHECK(Flush.Hdr.Type == VIRTIO_GPU_CMD_RESOURCE_FLUSH);

    CHECK(VioGpu3dBuildCtxCreate(&Ctx, 7, VIRTIO_GPU_CAPSET_VENUS, "LiberNT-Vulkan"));
    CHECK(Ctx.Hdr.CtxId == 7 && Ctx.ContextInit == VIRTIO_GPU_CAPSET_VENUS);
    CHECK(Ctx.Nlen == 14 && memcmp(Ctx.DebugName, "LiberNT-Vulkan", 14) == 0);

    CHECK(VioGpu3dBuildCreate3D(&C3d, 9, 2, 1, 0x0A, 512, 512, 1));
    CHECK(C3d.Hdr.Type == VIRTIO_GPU_CMD_RESOURCE_CREATE_3D && C3d.ArraySize == 1);
    CHECK(!VioGpu3dBuildCreate3D(&C3d, 9, 2, 1, 0x0A, 0, 512, 1));

    CHECK(VioGpu3dBuildSubmit3D(&Sub, 7, 42, 256));
    CHECK((Sub.Hdr.Flags & VIRTIO_GPU_FLAG_FENCE) != 0 && Sub.Hdr.FenceId == 42);
    CHECK(!VioGpu3dBuildSubmit3D(&Sub, 7, 42, 255)); /* unaligned dword stream rejected */
    CHECK(!VioGpu3dBuildSubmit3D(&Sub, 7, 42, 0));

    CHECK(VioGpu3dBuildCreateBlob(&Blob, 7, 10, VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST,
                                  VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE, 99, 65536, 16));
    CHECK(Blob.Size == 65536 && Blob.BlobId == 99);
    CHECK(!VioGpu3dBuildCreateBlob(&Blob, 7, 10, 0, 0, 99, 65536, 16));

    memset(&Resp, 0, sizeof(Resp));
    Resp.Type = VIRTIO_GPU_RESP_OK_NODATA;
    CHECK(VioGpu3dValidateResponse(&Resp, VIRTIO_GPU_RESP_OK_NODATA));
    Resp.Type = VIRTIO_GPU_RESP_ERR_INVALID_RESOURCE_ID;
    CHECK(!VioGpu3dValidateResponse(&Resp, 0));

    {
        VIRTIO_GPU_CTRL_HDR DispReq;
        VIRTIO_GPU_ATTACH_BACKING_SINGLE Attach;
        VIRTIO_GPU_RESOURCE_UNREF Unref;
        VIRTIO_GPU_RESP_DISPLAY_INFO DispResp;
        uint32_t W = 0, H = 0;

        CHECK(sizeof(VIRTIO_GPU_ATTACH_BACKING_SINGLE) == 48);
        CHECK(VioGpu3dBuildGetDisplayInfo(&DispReq));
        CHECK(DispReq.Type == VIRTIO_GPU_CMD_GET_DISPLAY_INFO);
        CHECK(!VioGpu3dBuildGetDisplayInfo(NULL));

        CHECK(VioGpu3dBuildAttachBackingSingle(&Attach, 3, 0x80000000ULL, 1280u * 720u * 4u));
        CHECK(Attach.Attach.Hdr.Type == VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING);
        CHECK(Attach.Attach.ResourceId == 3 && Attach.Attach.NrEntries == 1u);
        CHECK(Attach.Entry.Addr == 0x80000000ULL && Attach.Entry.Length == 1280u * 720u * 4u);
        CHECK(!VioGpu3dBuildAttachBackingSingle(&Attach, 0, 0x80000000ULL, 4096));
        CHECK(!VioGpu3dBuildAttachBackingSingle(&Attach, 3, 0, 4096));
        CHECK(!VioGpu3dBuildAttachBackingSingle(&Attach, 3, 0x80000000ULL, 0));

        CHECK(VioGpu3dBuildResourceUnref(&Unref, 3));
        CHECK(Unref.Hdr.Type == VIRTIO_GPU_CMD_RESOURCE_UNREF && Unref.ResourceId == 3);
        CHECK(!VioGpu3dBuildResourceUnref(&Unref, 0));

        memset(&DispResp, 0, sizeof(DispResp));
        DispResp.Hdr.Type = VIRTIO_GPU_RESP_OK_DISPLAY_INFO;
        DispResp.Pmodes[0].Enabled = 1;
        DispResp.Pmodes[0].Rect.Width = 1280;
        DispResp.Pmodes[0].Rect.Height = 720;
        CHECK(VioGpu3dExtractDisplayMode(&DispResp, 0, &W, &H));
        CHECK(W == 1280 && H == 720);
        CHECK(!VioGpu3dExtractDisplayMode(&DispResp, 1, &W, &H));
        CHECK(!VioGpu3dExtractDisplayMode(&DispResp, VIRTIO_GPU_MAX_SCANOUTS, &W, &H));
        DispResp.Hdr.Type = VIRTIO_GPU_RESP_OK_NODATA;
        CHECK(!VioGpu3dExtractDisplayMode(&DispResp, 0, &W, &H));
    }
}

int
main(void)
{
    TestStructSizes();
    TestCapsAndAllocators();
    TestCommands2DAnd3D();
    HOST_CHECK_DONE();
}
