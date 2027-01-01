/*
 * PROJECT:     LiberNT AMD RDNA 2/3/4 WDDM 3.2 Display Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room AMD RDNA PCI family table and PM4 Type-3 command ring encoder
 */

#include <string.h>
#include "amdgpu_proto.h"

int AmdGpuGetRdnaGeneration(uint16_t VendorId, uint16_t DeviceId)
{
    if (VendorId != AMD_PCI_VENDOR_ID)
        return 0;
    switch (DeviceId)
    {
        case AMD_DEV_NAVI21:
        case AMD_DEV_NAVI22:
        case AMD_DEV_NAVI23:
            return 2;
        case AMD_DEV_NAVI31:
        case AMD_DEV_NAVI32:
        case AMD_DEV_NAVI33:
        case AMD_DEV_PHOENIX_APU:
            return 3;
        default:
            return 0;
    }
}

void AmdGpuPm4Init(AMDGPU_PM4_RING *Ring)
{
    if (!Ring)
        return;
    memset(Ring, 0, sizeof(*Ring));
    Ring->Mask = AMDGPU_PM4_RING_DWORDS - 1U;
}

static uint32_t RingFreeDwords(const AMDGPU_PM4_RING *Ring)
{
    return (AMDGPU_PM4_RING_DWORDS - 1U) - ((Ring->Wptr - Ring->Rptr) & Ring->Mask);
}

static void RingWrite(AMDGPU_PM4_RING *Ring, uint32_t Word)
{
    Ring->Buffer[Ring->Wptr & Ring->Mask] = Word;
    Ring->Wptr++;
}

int AmdGpuPm4EmitNop(AMDGPU_PM4_RING *Ring, uint32_t Count)
{
    uint32_t i;
    if (!Ring || Count == 0U || Count > RingFreeDwords(Ring))
        return 0;
    RingWrite(Ring, AMDGPU_PACKET3(PACKET3_NOP, Count));
    for (i = 1U; i < Count; ++i)
        RingWrite(Ring, 0U);
    return 1;
}

int AmdGpuPm4EmitSetShReg(AMDGPU_PM4_RING *Ring, uint32_t RegOffset, uint32_t Value)
{
    if (!Ring || RingFreeDwords(Ring) < 3U)
        return 0;
    RingWrite(Ring, AMDGPU_PACKET3(PACKET3_SET_SH_REG, 2U));
    RingWrite(Ring, RegOffset & 0xFFFFU);
    RingWrite(Ring, Value);
    return 1;
}

int AmdGpuPm4EmitReleaseMemFence(AMDGPU_PM4_RING *Ring, uint64_t FenceGpuVa, uint32_t FenceSeq)
{
    if (!Ring || FenceGpuVa == 0ULL || (FenceGpuVa & 3ULL) != 0ULL || RingFreeDwords(Ring) < 7U)
        return 0;
    RingWrite(Ring, AMDGPU_PACKET3(PACKET3_RELEASE_MEM, 6U));
    RingWrite(Ring, 0x00000028U); /* EOP_TS event */
    RingWrite(Ring, 0x01000000U); /* 32-bit fence data select */
    RingWrite(Ring, (uint32_t)(FenceGpuVa & 0xFFFFFFFFULL));
    RingWrite(Ring, (uint32_t)(FenceGpuVa >> 32));
    RingWrite(Ring, FenceSeq);
    RingWrite(Ring, 0U);
    return 1;
}
