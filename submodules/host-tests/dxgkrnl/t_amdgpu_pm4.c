/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     AMD RDNA PCI family table and PM4 Type-3 command ring unit tests
 */

#include <hostcheck.h>
#include "../../drivers/directx/amdgpu/pm4_ring.c"

int main(void)
{
    AMDGPU_PM4_RING Ring;

    HOST_CHECK(AmdGpuGetRdnaGeneration(AMD_PCI_VENDOR_ID, AMD_DEV_NAVI21) == 2);
    HOST_CHECK(AmdGpuGetRdnaGeneration(AMD_PCI_VENDOR_ID, AMD_DEV_NAVI31) == 3);
    HOST_CHECK(AmdGpuGetRdnaGeneration(0x8086U, 0x56A0U) == 0);

    AmdGpuPm4Init(&Ring);
    HOST_CHECK(AmdGpuPm4EmitNop(&Ring, 2U) == 1 && Ring.Wptr == 2U);
    HOST_CHECK(AmdGpuPm4EmitSetShReg(&Ring, 0x0400U, 0x12345678U) == 1 && Ring.Wptr == 5U);
    HOST_CHECK(AmdGpuPm4EmitReleaseMemFence(&Ring, 0x0000000100004000ULL, 77U) == 1 && Ring.Wptr == 12U);
    HOST_CHECK(AmdGpuPm4EmitReleaseMemFence(&Ring, 0x0000000100004001ULL, 78U) == 0); /* unaligned rejected */

    HOST_CHECK_DONE();
}
