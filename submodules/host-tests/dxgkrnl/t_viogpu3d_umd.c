/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDDM 3.2 VirGL/Venus UMD command encoder, resource lifecycle & escape submission tests
 */

#include <hostcheck.h>
#include <string.h>
#include "drivers/directx/viogpu3d/viogpu3d_cmd.c"
#include "drivers/directx/viogpu3d/virgl_escape.c"
#include "dll/directx/viogpu3d_umd/viogpu3d_umd_core.c"

int main(void)
{
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    VIOGPU_UMD_DEVICE Dev;
    VIRTIO_GPU_CMD_SUBMIT GpuCmd;
    uint32_t ResH = 0;
    uint64_t FenceId = 0;
    uint32_t Frame;

    VioGpu3dCapsInit(&Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1U, 2U);
    VioGpu3dBridgeInit(&Bridge, &Caps);

    /* Create D3D12 Venus context (capset 4) */
    HOST_CHECK(VioGpuUmdCreateContext(&Dev, &Bridge, VIRTIO_GPU_CAPSET_VENUS, "d3d12_venus") == 1);
    HOST_CHECK(Dev.CtxId != 0U && Dev.CapsetId == VIRTIO_GPU_CAPSET_VENUS);

    /* Resource bounds & explicit destroy */
    HOST_CHECK(VioGpuUmdCreateResource(&Dev, 0U, 1080U, 87U, 0x28U, &ResH) == 0);
    HOST_CHECK(VioGpuUmdCreateResource(&Dev, VIOGPU_UMD_MAX_DIMENSION + 1U, 64U, 87U, 0x28U, &ResH) == 0);
    HOST_CHECK(VioGpuUmdCreateResource(&Dev, 1920U, 1080U, 87U, 0x28U, &ResH) == 1 && ResH == 1U);
    HOST_CHECK(Dev.ActiveResourceCount == 1U);
    HOST_CHECK(VioGpuUmdRecordViewport(&Dev, 1920U, 1080U) == 1);
    HOST_CHECK(VioGpuUmdRecordClear(&Dev, 0x01U, 0xFF336699U, 0x3F800000U) == 1);
    HOST_CHECK(VioGpuUmdRecordDraw(&Dev, 0U, 3U, 4U) == 1);
    HOST_CHECK(Dev.CmdWordCount == 11U);

    HOST_CHECK(VioGpuUmdFlushToEscape(&Dev, &Bridge, &GpuCmd, &FenceId) == 1);
    HOST_CHECK(Dev.CmdWordCount == 0U);
    HOST_CHECK(FenceId == 1ULL);
    HOST_CHECK(GpuCmd.Size == 11U * 4U);
    HOST_CHECK(VioGpuUmdQueryFenceComplete(&Dev, &Bridge, FenceId) == 0);
    HOST_CHECK(VioGpuUmdQueryFenceComplete(&Dev, &Bridge, 999ULL) == 0);

    VioGpu3dBridgeSignalFence(&Bridge, 100ULL);
    HOST_CHECK(VioGpuUmdQueryFenceComplete(&Dev, &Bridge, FenceId) == 1);
    /* Fence beyond this device's LastFenceId must be rejected even if Bridge has completed higher fences */
    HOST_CHECK(VioGpuUmdQueryFenceComplete(&Dev, &Bridge, 50ULL) == 0);

    HOST_CHECK(VioGpuUmdDestroyResource(&Dev, ResH) == 1);
    HOST_CHECK(Dev.ActiveResourceCount == 0U);
    HOST_CHECK(VioGpuUmdDestroyResource(&Dev, ResH) == 0);

    /* Submit 48 consecutive single frames (> VIOGPU_UMD_MAX_RESOURCES = 32) without leaking slots */
    for (Frame = 0U; Frame < 48U; ++Frame)
    {
        uint64_t FrameFence = 0ULL;
        HOST_CHECK(VioGpuUmdSubmitSingleFrame(&Dev, &Bridge, 1280U, 720U, 0xFF112233U, 3U, &GpuCmd, &FrameFence) == 1);
        HOST_CHECK(FrameFence > 0ULL);
        HOST_CHECK(Dev.ActiveResourceCount == 0U);
        VioGpu3dBridgeSignalFence(&Bridge, FrameFence);
        HOST_CHECK(VioGpuUmdQueryFenceComplete(&Dev, &Bridge, FrameFence) == 1);
    }

    /* Failed single-frame submit (VertexCount == 0) must not leak resources or command words */
    HOST_CHECK(VioGpuUmdSubmitSingleFrame(&Dev, &Bridge, 1280U, 720U, 0xFF000000U, 0U, &GpuCmd, &FenceId) == 0);
    HOST_CHECK(Dev.ActiveResourceCount == 0U && Dev.CmdWordCount == 0U);

    /* Partial record failure (Viewport fits 3 words, Clear needs 4) rolls back CmdWordCount and releases resource */
    Dev.CmdWordCount = VIOGPU_UMD_MAX_CMD_WORDS - 5U;
    HOST_CHECK(VioGpuUmdSubmitSingleFrame(&Dev, &Bridge, 64U, 64U, 0U, 3U, &GpuCmd, &FenceId) == 0);
    HOST_CHECK(Dev.ActiveResourceCount == 0U);
    HOST_CHECK(Dev.CmdWordCount == VIOGPU_UMD_MAX_CMD_WORDS - 5U);
    VioGpuUmdResetCommands(&Dev);
    HOST_CHECK(Dev.CmdWordCount == 0U);

    /* Destroy context releases slot in Bridge and zeroes Dev */
    HOST_CHECK(VioGpuUmdDestroyContext(&Dev, &Bridge) == 1);
    HOST_CHECK(Dev.CtxId == 0U);
    HOST_CHECK(VioGpuUmdDestroyContext(&Dev, &Bridge) == 0);
    HOST_CHECK(VioGpuUmdCreateResource(&Dev, 64U, 64U, 87U, 1U, &ResH) == 0);

    return HOST_CHECK_DONE();
}
