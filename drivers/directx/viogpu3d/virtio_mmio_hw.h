/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OASIS VirtIO 1.2 PCI COMMON_CFG state machine & NOTIFY_CFG doorbell helper
 */

#ifndef LIBERNT_VIOGPU3D_VIRTIO_MMIO_HW_H
#define LIBERNT_VIOGPU3D_VIRTIO_MMIO_HW_H

#include <stdint.h>
#include <stddef.h>
#include "virtio_pci.h"

/* VirtIO 1.2 §4.1.4.3 PCI COMMON_CFG register offsets */
#define VIRTIO_COMMON_DEV_FEAT_SEL   0x00U
#define VIRTIO_COMMON_DEV_FEAT       0x04U
#define VIRTIO_COMMON_DRV_FEAT_SEL   0x08U
#define VIRTIO_COMMON_DRV_FEAT       0x0CU
#define VIRTIO_COMMON_MSIX_CFG       0x10U
#define VIRTIO_COMMON_NUM_QUEUES     0x12U
#define VIRTIO_COMMON_DEV_STATUS     0x14U
#define VIRTIO_COMMON_CFG_GEN        0x15U
#define VIRTIO_COMMON_Q_SELECT       0x16U
#define VIRTIO_COMMON_Q_SIZE         0x18U
#define VIRTIO_COMMON_Q_MSIX_VEC     0x1AU
#define VIRTIO_COMMON_Q_ENABLE       0x1CU
#define VIRTIO_COMMON_Q_NOTIFY_OFF   0x1EU
#define VIRTIO_COMMON_Q_DESC_LO      0x20U
#define VIRTIO_COMMON_Q_DESC_HI      0x24U
#define VIRTIO_COMMON_Q_DRV_LO       0x28U
#define VIRTIO_COMMON_Q_DRV_HI       0x2CU
#define VIRTIO_COMMON_Q_DEV_LO       0x30U
#define VIRTIO_COMMON_Q_DEV_HI       0x34U

#define VIRTIO_F_VERSION_1           (1ULL << 32)

typedef struct _VIRTIO_MMIO_OPS
{
    uint8_t  (*Read8)(void *Ctx, uint8_t Bar, uint32_t Offset);
    uint16_t (*Read16)(void *Ctx, uint8_t Bar, uint32_t Offset);
    uint32_t (*Read32)(void *Ctx, uint8_t Bar, uint32_t Offset);
    void     (*Write8)(void *Ctx, uint8_t Bar, uint32_t Offset, uint8_t Val);
    void     (*Write16)(void *Ctx, uint8_t Bar, uint32_t Offset, uint16_t Val);
    void     (*Write32)(void *Ctx, uint8_t Bar, uint32_t Offset, uint32_t Val);
    void     *Ctx;
} VIRTIO_MMIO_OPS;

typedef struct _VIRTIO_QUEUE_HW_CONFIG
{
    uint16_t QueueIndex;
    uint16_t QueueSize;
    uint16_t NotifyOff;
    uint32_t DoorbellOffset;
} VIRTIO_QUEUE_HW_CONFIG;

int VirtioPciHwReset(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops);
int VirtioPciHwNegotiateFeatures(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                                 uint64_t DriverFeatures, uint64_t *NegotiatedOut);
int VirtioPciHwEnableQueue(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                           uint16_t QueueIndex, uint16_t DesiredSize,
                           uint64_t DescPa, uint64_t AvailPa, uint64_t UsedPa,
                           VIRTIO_QUEUE_HW_CONFIG *CfgOut);
int VirtioPciHwSetDriverOk(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops);
int VirtioPciHwRingDoorbell(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                            const VIRTIO_QUEUE_HW_CONFIG *QueueCfg);

#endif /* LIBERNT_VIOGPU3D_VIRTIO_MMIO_HW_H */
