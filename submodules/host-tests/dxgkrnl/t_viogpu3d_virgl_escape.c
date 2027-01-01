/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 3D VirGL/Venus UMD escape bridge and fence tracking tests
 */

#include <hostcheck.h>
#include <string.h>
#include "virgl_escape.h"

int main(void)
{
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU3D_ESCAPE_CREATE_CTX CtxReq;
    VIOGPU3D_ESCAPE_SUBMIT_3D SubReq;
    VIRTIO_GPU_CTX_CREATE CtxCmd;
    VIRTIO_GPU_CMD_SUBMIT SubCmd;
    uint32_t GoodStream[5] = {
        VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0, 2), 0x00000001U, 0x3F800000U,
        VIRGL_CMD0(VIRGL_CCMD_DRAW_VBO, 0, 1), 3U
    };
    uint32_t BadStream[2] = { VIRGL_CMD0(VIRGL_CCMD_CLEAR, 0, 10), 0U };

    VioGpu3dCapsInit(&Caps, VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT, 1, 2);
    VioGpu3dBridgeInit(&Bridge, &Caps);

    memset(&CtxReq, 0, sizeof(CtxReq));
    CtxReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    CtxReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    CtxReq.Hdr.Op = VIOGPU3D_ESC_CREATE_CONTEXT;
    CtxReq.CapsetId = VIRTIO_GPU_CAPSET_VENUS;
    strcpy(CtxReq.DebugName, "Mesa-Venus-VK");
    HOST_CHECK(VioGpu3dBridgeCreateCtx(&Bridge, &CtxReq, &CtxCmd) == 1);
    HOST_CHECK(CtxReq.OutCtxId == 1U && CtxCmd.ContextInit == VIRTIO_GPU_CAPSET_VENUS);

    memset(&SubReq, 0, sizeof(SubReq));
    SubReq.Hdr.Magic = VIOGPU3D_ESCAPE_MAGIC;
    SubReq.Hdr.Version = VIOGPU3D_ESCAPE_VERSION;
    SubReq.Hdr.Op = VIOGPU3D_ESC_SUBMIT_3D;
    SubReq.CtxId = CtxReq.OutCtxId;
    SubReq.PayloadBytes = sizeof(GoodStream);
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, GoodStream, 5, &SubCmd) == 1);
    HOST_CHECK(SubReq.OutFenceId == 1ULL && SubCmd.Hdr.FenceId == 1ULL);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, 1ULL) == 0);

    /* Truncated VirGL stream must be rejected */
    SubReq.PayloadBytes = sizeof(BadStream);
    HOST_CHECK(VioGpu3dBridgeSubmit3D(&Bridge, &SubReq, BadStream, 2, &SubCmd) == 0);

    /* Fence completion */
    VioGpu3dBridgeSignalFence(&Bridge, 1ULL);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, 1ULL) == 1);
    HOST_CHECK(Bridge.PendingFenceCount == 0U);
    HOST_CHECK(VioGpu3dBridgeDestroyCtx(&Bridge, CtxReq.OutCtxId) == 1);

    HOST_CHECK_DONE();
}
