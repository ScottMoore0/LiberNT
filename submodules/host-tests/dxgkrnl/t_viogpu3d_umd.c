/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 VirGL/Venus UMD command encoder & escape submission tests
 */

#include <hostcheck.h>
#include <string.h>
#include "viogpu3d_umd.h"

int main(void)
{
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU_UMD_DEVICE Dev;
    VIRTIO_GPU_CMD_SUBMIT GpuCmd;
    uint32_t ResH = 0;
    uint64_t FenceId = 0;

    VioGpu3dCapsInit(&Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1U, 2U);
    VioGpu3dBridgeInit(&Bridge, &Caps);

    HOST_CHECK(VioGpuUmdCreateContext(&Dev, &Bridge, 1U, "d3d12_test") == 1);
    HOST_CHECK(Dev.CtxId != 0U);

    HOST_CHECK(VioGpuUmdCreateResource(&Dev, 1920U, 1080U, 87U, 0x28U, &ResH) == 1 && ResH == 1U);
    HOST_CHECK(VioGpuUmdRecordViewport(&Dev, 1920U, 1080U) == 1);
    HOST_CHECK(VioGpuUmdRecordClear(&Dev, 0x01U, 0xFF336699U, 0x3F800000U) == 1);
    HOST_CHECK(VioGpuUmdRecordDraw(&Dev, 0U, 3U, 4U) == 1);
    HOST_CHECK(Dev.CmdWordCount == 11U);

    HOST_CHECK(VioGpuUmdFlushToEscape(&Dev, &Bridge, &GpuCmd, &FenceId) == 1);
    HOST_CHECK(Dev.CmdWordCount == 0U);
    HOST_CHECK(FenceId != 0ULL);
    HOST_CHECK(GpuCmd.Size == 11U * 4U);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, FenceId) == 0);

    VioGpu3dBridgeSignalFence(&Bridge, FenceId);
    HOST_CHECK(VioGpu3dBridgeIsFenceComplete(&Bridge, FenceId) == 1);

    HOST_CHECK_DONE();
}
