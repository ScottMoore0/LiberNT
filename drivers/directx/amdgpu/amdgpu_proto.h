/*
 * PROJECT:     LiberNT AMD RDNA 2/3/4 WDDM 3.2 Display Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room AMD RDNA PCI family table, PM4 Type-3 packet ring, and GART validation
 */

#ifndef LIBERNT_AMDGPU_PROTO_H
#define LIBERNT_AMDGPU_PROTO_H

#include <stdint.h>
#include <stddef.h>

#define AMD_PCI_VENDOR_ID       0x1002U
#define AMD_DEV_NAVI21          0x73BFU
#define AMD_DEV_NAVI22          0x73DFU
#define AMD_DEV_NAVI23          0x73FFU
#define AMD_DEV_NAVI31          0x744CU
#define AMD_DEV_NAVI32          0x747EU
#define AMD_DEV_NAVI33          0x7480U
#define AMD_DEV_PHOENIX_APU     0x15BFU

/* AMD PM4 Type-3 header: [31:30]=3, [29:16]=(count-1), [15:8]=opcode */
#define AMDGPU_PACKET3(op, n) \
    ((3U << 30) | ((((uint32_t)(n) - 1U) & 0x3FFFU) << 16) | (((uint32_t)(op) & 0xFFU) << 8))

#define PACKET3_NOP             0x10U
#define PACKET3_DRAW_INDEX_AUTO 0x2DU
#define PACKET3_RELEASE_MEM     0x49U
#define PACKET3_SET_CONTEXT_REG 0x69U
#define PACKET3_SET_SH_REG      0x76U

#define AMDGPU_PM4_RING_DWORDS  256U

typedef struct _AMDGPU_PM4_RING
{
    uint32_t Wptr;
    uint32_t Rptr;
    uint32_t Mask;
    uint32_t Buffer[AMDGPU_PM4_RING_DWORDS];
} AMDGPU_PM4_RING;

int AmdGpuGetRdnaGeneration(uint16_t VendorId, uint16_t DeviceId);
void AmdGpuPm4Init(AMDGPU_PM4_RING *Ring);
int AmdGpuPm4EmitNop(AMDGPU_PM4_RING *Ring, uint32_t Count);
int AmdGpuPm4EmitSetShReg(AMDGPU_PM4_RING *Ring, uint32_t RegOffset, uint32_t Value);
int AmdGpuPm4EmitReleaseMemFence(AMDGPU_PM4_RING *Ring, uint64_t FenceGpuVa, uint32_t FenceSeq);

#endif /* LIBERNT_AMDGPU_PROTO_H */
