/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 3D VirGL/Venus UMD escape bridge, resource paging, and fence tracking tests
 */

#include <hostcheck.h>
#include <string.h>
#include "drivers/directx/viogpu3d/viogpu3d_cmd.c"
#include "drivers/directx/viogpu3d/virgl_escape.c"

static void
TestQueryCapsAndCapsetGates(void)
{
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU3D_ESCAPE_QUERY_CAPS QReq;
    VIOGPU3D_ESCAPE_CREATE_CTX CtxReq;
    VIRTIO_GPU_CTX_CREATE CtxCmd;

    /* Feature-gated caps: VirGL only (no CONTEXT_INIT, no RESOURCE_BLOB) */
    VioGpu3dCapsInit(&Caps, VIRTIO_GPU_F_VIRGL, 1U, 1U);
    VioGpu3dBridgeInit(&Bridge, &Caps);

    memset(&QReq, 0, sizeof(QReq));
    QReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    QReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    QReq.Hdr.Op = VIOGPU3D_ESC_QUERY_CAPS;
    HOST_CHECK(VioGpu3dBridgeQueryCaps(&Bridge, &QReq) == 1);
    HOST_CHECK(QReq.NegotiatedFeatures == VIRTIO_GPU_F_VIRGL);
    HOST_CHECK((QReq.SupportedCapsetMask & (1U << VIRTIO_GPU_CAPSET_VIRGL2)) != 0U);
    HOST_CHECK((QReq.SupportedCapsetMask & (1U << VIRTIO_GPU_CAPSET_VENUS)) == 0U);
    HOST_CHECK(QReq.MaxSubmitBytes == VIOGPU3D_MAX_SUBMIT_BYTES);

    /* Bad version rejected */
    QReq.Hdr.Version = 2U;
    HOST_CHECK(VioGpu3dBridgeQueryCaps(&Bridge, &QReq) == 0);

    /* Venus context rejected without VIRTIO_GPU_F_CONTEXT_INIT */
    memset(&CtxReq, 0, sizeof(CtxReq));
    CtxReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    CtxReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    CtxReq.Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
    CtxReq.CapsetId = VIRTIO_GPU_CAPSET_VENUS;
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 0);

    /* Invalid capset 0 and 99 rejected */
    CtxReq.CapsetId = 0U;
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 0);
    CtxReq.CapsetId = 99U;
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 0);

    /* VirGL2 allowed */
    CtxReq.CapsetId = VIRTIO_GPU_CAPSET_VIRGL2;
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 1);
    HOST_CHECK(CtxReq.OutCtxId == 1U);

    /* Blob creation rejected without VIRTIO_GPU_F_RESOURCE_BLOB */
    {
        VIOGPU3D_ESCAPE_CREATE_BLOB BReq;
        VIRTIO_GPU_RESOURCE_CREATE_BLOB BCmd;
        memset(&BReq, 0, sizeof(BReq));
        BReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        BReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        BReq.Hdr.Op = VIOGPU3D_ESC_CREATE_BLOB;
        BReq.CtxId = CtxReq.OutCtxId;
        BReq.BlobMem = VIRTIO_GPU_BLOB_MEM_HOST3D;
        BReq.BlobFlags = VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE;
        BReq.SizeBytes = 4096ULL;
        HOST_CHECK(VioGpu3dBridgeCreateBlob(&Bridge, &BReq, &BCmd) == 0);
    }
}

static void
TestResourcesBlobsPagingAndFences(void)
{
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU3D_ESCAPE_CREATE_CTX CtxReq;
    VIOGPU3D_ESCAPE_CREATE_RES_3D ResReq;
    VIOGPU3D_ESCAPE_CREATE_BLOB BlobReq;
    VIOGPU3D_ESCAPE_SUBMIT_3D SubReq;
    VIOGPU3D_ESCAPE_WAIT_FENCE WaitReq;
    VIOGPU3D_ESCAPE_QUERY_CAPS QReq;
    VIRTIO_GPU_CTX_CREATE CtxCmd;
    VIRTIO_GPU_RESOURCE_CREATE_3D ResCmd;
    VIRTIO_GPU_RESOURCE_CREATE_BLOB BlobCmd;
    VIRTIO_GPU_CMD_SUBMIT SubCmd;
    uint32_t GoodStream[5] = {
        VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0, 2), 0x00000001U, 0x3F800000U,
        VIRGL_CMD0(VIRGL_CCMD_DRAW_VBO, 0, 1), 3U
    };
    uint32_t BadStream[2] = { VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0, 10), 0U };
    uint32_t i;

    VioGpu3dCapsInit(&Caps, VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT, 1U, 2U);
    VioGpu3dBridgeInit(&Bridge, &Caps);

    memset(&CtxReq, 0, sizeof(CtxReq));
    CtxReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    CtxReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    CtxReq.Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
    CtxReq.CapsetId = VIRTIO_GPU_CAPSET_VENUS;
    strcpy(CtxReq.DebugName, "Mesa-Venus-VK");
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 1);
    HOST_CHECK(CtxReq.OutCtxId == 1U && CtxCmd.ContextInit == VIRTIO_GPU_CAPSET_VENUS);

    /* Create 3D resource and verify default residency accounting */
    memset(&ResReq, 0, sizeof(ResReq));
    ResReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    ResReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    ResReq.Hdr.Op = VIOGPU3D_ESC_CREATE_RESOURCE_3D;
    ResReq.CtxId = CtxReq.OutCtxId;
    ResReq.Target = 2U;
    ResReq.Format = 87U;
    ResReq.Bind = 1U;
    ResReq.Width = 256U;
    ResReq.Height = 256U;
    ResReq.Depth = 1U;
    HOST_CHECK(VioGpu3dBridgeCreateResource3D(&Bridge, &ResReq, &ResCmd) == 1);
    HOST_CHECK(ResReq.OutResourceId == 1U && ResCmd.ResourceId == 1U);
    HOST_CHECK(ResReq.SizeBytes == 256ULL * 256ULL * 4ULL);
    HOST_CHECK(Bridge.ActiveResourceCount == 1U);
    HOST_CHECK(Bridge.ResidentBytes == 256ULL * 256ULL * 4ULL);

    /* Invalid 3D dimensions rejected without allocating resource ID */
    ResReq.Width = 0U;
    HOST_CHECK(VioGpu3dBridgeCreateResource3D(&Bridge, &ResReq, &ResCmd) == 0);
    HOST_CHECK(Bridge.ActiveResourceCount == 1U);

    /* Evict and re-page resource (idempotent transitions) */
    HOST_CHECK(VioGpu3dBridgeSetResourceResidency(&Bridge, 1U, 0U) == 1);
    HOST_CHECK(Bridge.ResidentBytes == 0ULL);
    HOST_CHECK(VioGpu3dBridgeSetResourceResidency(&Bridge, 1U, 0U) == 1);
    HOST_CHECK(Bridge.ResidentBytes == 0ULL);
    HOST_CHECK(VioGpu3dBridgeSetResourceResidency(&Bridge, 1U, 1U) == 1);
    HOST_CHECK(Bridge.ResidentBytes == 256ULL * 256ULL * 4ULL);
    HOST_CHECK(VioGpu3dBridgeSetResourceResidency(&Bridge, 9999U, 1U) == 0);

    /* Create host3d blob resource */
    memset(&BlobReq, 0, sizeof(BlobReq));
    BlobReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    BlobReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    BlobReq.Hdr.Op = VIOGPU3D_ESC_CREATE_BLOB;
    BlobReq.CtxId = CtxReq.OutCtxId;
    BlobReq.BlobMem = VIRTIO_GPU_BLOB_MEM_HOST3D;
    BlobReq.BlobFlags = VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE | VIRTIO_GPU_BLOB_FLAG_USE_SHAREABLE;
    BlobReq.BlobId = 42ULL;
    BlobReq.SizeBytes = 65536ULL;
    HOST_CHECK(VioGpu3dBridgeCreateBlob(&Bridge, &BlobReq, &BlobCmd) == 1);
    HOST_CHECK(BlobReq.OutResourceId == 2U && BlobCmd.ResourceId == 2U && BlobCmd.Size == 65536ULL);
    HOST_CHECK(Bridge.ActiveResourceCount == 2U);
    HOST_CHECK(Bridge.ResidentBytes == 256ULL * 256ULL * 4ULL + 65536ULL);

    /* Wrong context cannot destroy resource */
    HOST_CHECK(VioGpu3dBridgeDestroyResource(&Bridge, 99U, 2U) == 0);
    HOST_CHECK(VioGpu3dBridgeDestroyResource(&Bridge, CtxReq.OutCtxId, 2U) == 1);
    HOST_CHECK(Bridge.ActiveResourceCount == 1U);
    HOST_CHECK(Bridge.ResidentBytes == 256ULL * 256ULL * 4ULL);

    /* Submit 3D command stream: bad version and overflow WordCount must be rejected */
    memset(&SubReq, 0, sizeof(SubReq));
    SubReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    SubReq.Hdr.Version = 99U;
    SubReq.Hdr.Op = VIOGPU3D_ESC_SUBMIT_3D;
    SubReq.CtxId = CtxReq.OutCtxId;
    SubReq.PayloadBytes = sizeof(GoodStream);
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, GoodStream, 5U, &SubCmd) == 0);

    SubReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    SubReq.PayloadBytes = 4U;
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, GoodStream, 0x40000001U, &SubCmd) == 0);

    /* Valid submit */
    SubReq.PayloadBytes = sizeof(GoodStream);
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, GoodStream, 5U, &SubCmd) == 1);
    HOST_CHECK(SubReq.OutFenceId == 1ULL && SubCmd.Hdr.FenceId == 1ULL);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, 1ULL) == 0);

    /* WaitFence escape reports incomplete before signal, complete after signal */
    memset(&WaitReq, 0, sizeof(WaitReq));
    WaitReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    WaitReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    WaitReq.Hdr.Op = VIOGPU3D_ESC_WAIT_FENCE;
    WaitReq.FenceId = 0ULL;
    HOST_CHECK(VioGpu3dBridgeWaitFence(&Bridge, &WaitReq) == 0);
    WaitReq.FenceId = 1ULL;
    HOST_CHECK(VioGpu3dBridgeWaitFence(&Bridge, &WaitReq) == 1);
    HOST_CHECK(WaitReq.OutCompleted == 0U && WaitReq.OutCurrentFenceId == 0ULL);

    /* Truncated VirGL stream must be rejected */
    SubReq.PayloadBytes = sizeof(BadStream);
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, BadStream, 2U, &SubCmd) == 0);

    /* Fence completion */
    VioGpu3dBridgeSignalFence(&Bridge, 1ULL);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, 1ULL) == 1);
    HOST_CHECK(Bridge.PendingFenceCount == 0U);
    HOST_CHECK(VioGpu3dBridgeWaitFence(&Bridge, &WaitReq) == 1);
    HOST_CHECK(WaitReq.OutCompleted == 1U && WaitReq.OutCurrentFenceId == 1ULL);

    /* Fill remaining resource slots to verify capacity limit, then destroy context reclaims all */
    ResReq.Width = 16U;
    ResReq.Height = 16U;
    ResReq.SizeBytes = 1024ULL;
    for (i = 1U; i < VIOGPU3D_MAX_ACTIVE_RESOURCES; ++i)
        HOST_CHECK(VioGpu3dBridgeCreateResource3D(&Bridge, &ResReq, &ResCmd) == 1);
    HOST_CHECK(Bridge.ActiveResourceCount == VIOGPU3D_MAX_ACTIVE_RESOURCES);
    HOST_CHECK(VioGpu3dBridgeCreateResource3D(&Bridge, &ResReq, &ResCmd) == 0);

    /* QueryCaps reflects live counts before teardown */
    memset(&QReq, 0, sizeof(QReq));
    QReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    QReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    QReq.Hdr.Op = VIOGPU3D_ESC_QUERY_CAPS;
    HOST_CHECK(VioGpu3dBridgeQueryCaps(&Bridge, &QReq) == 1);
    HOST_CHECK(QReq.ActiveCtxCount == 1U && QReq.ActiveResourceCount == VIOGPU3D_MAX_ACTIVE_RESOURCES);
    HOST_CHECK(QReq.CompletedFenceId == 1ULL);

    /* Context teardown reclaims every owned resource and zeroes ResidentBytes */
    HOST_CHECK(VioGpu3dBridgeDestroyCtx(&Bridge, CtxReq.OutCtxId) == 1);
    HOST_CHECK(Bridge.ActiveResourceCount == 0U);
    HOST_CHECK(Bridge.ResidentBytes == 0ULL);
    HOST_CHECK(VioGpu3dBridgeDestroyCtx(&Bridge, CtxReq.OutCtxId) == 0);
}

int main(void)
{
    TestQueryCapsAndCapsetGates();
    TestResourcesBlobsPagingAndFences();
    {
        VIOGPU3D_CAPS DbgCaps;
        VIOGPU3D_UMD_BRIDGE DbgBridge;
        VIOGPU3D_ESCAPE_QUERY_CAPS Q;
        VIOGPU3D_ESCAPE_CREATE_CTX Cc;
        VIOGPU3D_ESCAPE_CREATE_RES_3D Cr;
        VIOGPU3D_ESCAPE_CREATE_BLOB Cb;
        VIOGPU3D_ESCAPE_WAIT_FENCE Wf;
        VIOGPU3D_ESCAPE_DESTROY_CTX Dc;
        VIRTIO_GPU_CTX_CREATE OutCtx;
        VIRTIO_GPU_CMD_SUBMIT OutSub;
        uint32_t CmdType = 0;
        struct {
            VIOGPU3D_ESCAPE_SUBMIT_3D Req;
            uint32_t Words[4];
        } SubBuf;

        VioGpu3dCapsInit(&DbgCaps,
                         VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                         1U, 2U);
        VioGpu3dBridgeInit(&DbgBridge, &DbgCaps);

        memset(&Q, 0, sizeof(Q));
        Q.Hdr.Magic = 0x12345678U;
        Q.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Q.Hdr.Op = VIOGPU3D_ESC_QUERY_CAPS;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Q, sizeof(Q), NULL, NULL, &CmdType) == -1);

        Q.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Q.Hdr.Version = 99U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Q, sizeof(Q), NULL, NULL, &CmdType) == 0);
        Q.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Q, sizeof(VIOGPU3D_ESCAPE_HDR), NULL, NULL, &CmdType) == 0);
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Q, sizeof(Q), NULL, NULL, &CmdType) == 1);
        HOST_CHECK(Q.NumCapsets == 2U && Q.ActiveCtxCount == 0U);

        memset(&Cc, 0, sizeof(Cc));
        Cc.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Cc.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Cc.Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
        Cc.CapsetId = VIRTIO_GPU_CAPSET_VENUS;
        memcpy(Cc.DebugName, "live", 5);
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Cc, sizeof(Cc), &OutCtx, NULL, &CmdType) == 1);
        HOST_CHECK(CmdType == VIRTIO_GPU_CMD_CTX_CREATE && Cc.OutCtxId != 0U);

        memset(&Cr, 0, sizeof(Cr));
        Cr.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Cr.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Cr.Hdr.Op = VIOGPU3D_ESC_CREATE_RESOURCE_3D;
        Cr.CtxId = Cc.OutCtxId;
        Cr.Target = 2U; Cr.Format = 1U; Cr.Bind = 1U;
        Cr.Width = 64U; Cr.Height = 64U; Cr.Depth = 1U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Cr, sizeof(Cr), NULL, NULL, &CmdType) == 1);
        HOST_CHECK(Cr.OutResourceId != 0U);

        memset(&Cb, 0, sizeof(Cb));
        Cb.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Cb.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Cb.Hdr.Op = VIOGPU3D_ESC_CREATE_BLOB;
        Cb.CtxId = Cc.OutCtxId;
        Cb.BlobMem = VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST;
        Cb.BlobFlags = VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE;
        Cb.SizeBytes = 4096ULL;
        Cb.NrEntries = 1U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Cb, sizeof(Cb), NULL, NULL, &CmdType) == 1);
        HOST_CHECK(Cb.OutResourceId != 0U);

        memset(&SubBuf, 0, sizeof(SubBuf));
        SubBuf.Req.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        SubBuf.Req.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        SubBuf.Req.Hdr.Op = VIOGPU3D_ESC_SUBMIT_3D;
        SubBuf.Req.CtxId = Cc.OutCtxId;
        SubBuf.Req.PayloadBytes = 16U;
        SubBuf.Words[0] = VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0U, 3U);
        SubBuf.Words[1] = 1U; SubBuf.Words[2] = 0xFF00FF00U; SubBuf.Words[3] = 0U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &SubBuf, sizeof(SubBuf) - 4U, NULL, &OutSub, &CmdType) == 0);
        SubBuf.Req.PayloadBytes = 15U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &SubBuf, sizeof(SubBuf), NULL, &OutSub, &CmdType) == 0);
        SubBuf.Req.PayloadBytes = 16U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &SubBuf, sizeof(SubBuf), NULL, &OutSub, &CmdType) == 1);
        HOST_CHECK(CmdType == VIRTIO_GPU_CMD_SUBMIT_3D && SubBuf.Req.OutFenceId != 0ULL);

        VioGpu3dBridgeSignalFence(&DbgBridge, SubBuf.Req.OutFenceId);
        memset(&Wf, 0, sizeof(Wf));
        Wf.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Wf.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Wf.Hdr.Op = VIOGPU3D_ESC_WAIT_FENCE;
        Wf.FenceId = SubBuf.Req.OutFenceId;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Wf, sizeof(Wf), NULL, NULL, &CmdType) == 1);
        HOST_CHECK(Wf.OutCompleted == 1U);

        memset(&Dc, 0, sizeof(Dc));
        Dc.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
        Dc.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        Dc.Hdr.Op = VIOGPU3D_ESC_DESTROY_CONTEXT;
        Dc.CtxId = Cc.OutCtxId;
        Dc.Hdr.Version = 2U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Dc, sizeof(Dc), NULL, NULL, &CmdType) == 0);
        Dc.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Dc, sizeof(Dc), NULL, NULL, &CmdType) == 1);
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Dc, sizeof(Dc), NULL, NULL, &CmdType) == 0);

        Q.Hdr.Op = 99U;
        HOST_CHECK(VioGpu3dBridgeDispatchEscape(&DbgBridge, &Q, sizeof(Q), NULL, NULL, &CmdType) == 0);
    }

    return HOST_CHECK_DONE();
}
