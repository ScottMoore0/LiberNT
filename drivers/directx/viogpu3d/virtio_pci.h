/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OASIS VirtIO 1.2 PCI modern capability parser & split-virtqueue transport
 */

#ifndef LIBERNT_VIOGPU3D_VIRTIO_PCI_H
#define LIBERNT_VIOGPU3D_VIRTIO_PCI_H

#include <stdint.h>
#include <stddef.h>

#define PCI_CAP_ID_VNDR             0x09U

/* VirtIO PCI capability types (OASIS VirtIO 1.2 §4.1.4) */
#define VIRTIO_PCI_CAP_COMMON_CFG   1U
#define VIRTIO_PCI_CAP_NOTIFY_CFG   2U
#define VIRTIO_PCI_CAP_ISR_CFG      3U
#define VIRTIO_PCI_CAP_DEVICE_CFG   4U

/* VirtIO device status bits (§2.1) */
#define VIRTIO_STATUS_ACKNOWLEDGE   0x01U
#define VIRTIO_STATUS_DRIVER        0x02U
#define VIRTIO_STATUS_DRIVER_OK     0x04U
#define VIRTIO_STATUS_FEATURES_OK   0x08U
#define VIRTIO_STATUS_FAILED        0x80U

/* Split virtqueue descriptor flags (§2.7.5) */
#define VRING_DESC_F_NEXT           1U
#define VRING_DESC_F_WRITE          2U

#define VIOGPU_QUEUE_CONTROL        0U
#define VIOGPU_QUEUE_CURSOR         1U
#define VIOGPU_RING_SIZE            64U

#define VIRTIO_F_VERSION_1          (1ULL << 32)
#define VIRTIO_F_VERSION_1_HI_BIT   1U

#define VIRTIO_PCI_COMMON_DFSELECT  0x00U
#define VIRTIO_PCI_COMMON_DF        0x04U
#define VIRTIO_PCI_COMMON_GFSELECT  0x08U
#define VIRTIO_PCI_COMMON_GF        0x0CU
#define VIRTIO_PCI_COMMON_MSIX      0x10U
#define VIRTIO_PCI_COMMON_NUMQ      0x12U
#define VIRTIO_PCI_COMMON_STATUS    0x14U
#define VIRTIO_PCI_COMMON_CFGGEN    0x15U
#define VIRTIO_PCI_COMMON_Q_SELECT  0x16U
#define VIRTIO_PCI_COMMON_Q_SIZE    0x18U
#define VIRTIO_PCI_COMMON_Q_MSIX    0x1AU
#define VIRTIO_PCI_COMMON_Q_ENABLE  0x1CU
#define VIRTIO_PCI_COMMON_Q_NOFF    0x1EU
#define VIRTIO_PCI_COMMON_Q_DESCLO  0x20U
#define VIRTIO_PCI_COMMON_Q_DESCHI  0x24U
#define VIRTIO_PCI_COMMON_Q_AVAILLO 0x28U
#define VIRTIO_PCI_COMMON_Q_AVAILHI 0x2CU
#define VIRTIO_PCI_COMMON_Q_USEDLO  0x30U
#define VIRTIO_PCI_COMMON_Q_USEDHI  0x34U
#define VIRTIO_PCI_COMMON_MIN_LEN   0x38U

#define VIRTIO_GPU_DEVCFG_NUM_SCANOUTS 0x08U
#define VIRTIO_GPU_DEVCFG_NUM_CAPSETS  0x0CU

#pragma pack(push, 1)
typedef struct _VIRTIO_VRING_DESC
{
    uint64_t Addr;
    uint32_t Len;
    uint16_t Flags;
    uint16_t Next;
} VIRTIO_VRING_DESC;

typedef struct _VIRTIO_VRING_AVAIL
{
    uint16_t Flags;
    uint16_t Idx;
    uint16_t Ring[VIOGPU_RING_SIZE];
} VIRTIO_VRING_AVAIL;

typedef struct _VIRTIO_VRING_USED_ELEM
{
    uint32_t Id;
    uint32_t Len;
} VIRTIO_VRING_USED_ELEM;

typedef struct _VIRTIO_VRING_USED
{
    uint16_t Flags;
    uint16_t Idx;
    VIRTIO_VRING_USED_ELEM Ring[VIOGPU_RING_SIZE];
} VIRTIO_VRING_USED;
#pragma pack(pop)

typedef struct _VIRTIO_PCI_CAP_LOC
{
    uint8_t  Present;
    uint8_t  Bar;
    uint32_t Offset;
    uint32_t Length;
} VIRTIO_PCI_CAP_LOC;

typedef struct _VIRTIO_PCI_CAPS
{
    VIRTIO_PCI_CAP_LOC CommonCfg;
    VIRTIO_PCI_CAP_LOC NotifyCfg;
    VIRTIO_PCI_CAP_LOC IsrCfg;
    VIRTIO_PCI_CAP_LOC DeviceCfg;
    uint32_t NotifyOffMultiplier;
} VIRTIO_PCI_CAPS;

typedef struct _VIOGPU_SPLIT_VQ
{
    uint16_t QueueSize;
    uint16_t FreeHead;
    uint16_t LastUsedIdx;
    uint16_t NumFree;
    VIRTIO_VRING_DESC  Desc[VIOGPU_RING_SIZE];
    VIRTIO_VRING_AVAIL Avail;
    VIRTIO_VRING_USED  Used;
} VIOGPU_SPLIT_VQ;

int VirtioPciParseConfigCaps(const uint8_t *PciCfg, size_t CfgLen, VIRTIO_PCI_CAPS *Out);
int VirtioPciReadBarAddress(const uint8_t *PciCfg, size_t CfgLen, uint8_t Bar,
                            uint64_t *AddrOut, int *Is64BitOut);
int VirtioVqComputeNotifyOffset(const VIRTIO_PCI_CAPS *Caps, uint16_t QueueNotifyOff,
                                uint32_t *OffsetOut);
int VirtioVqInit(VIOGPU_SPLIT_VQ *Vq, uint16_t Size);
int VirtioVqSubmitReqResp(VIOGPU_SPLIT_VQ *Vq, uint64_t ReqPa, uint32_t ReqLen,
                          uint64_t RespPa, uint32_t RespLen, uint16_t *HeadOut);
int VirtioVqCompleteOne(VIOGPU_SPLIT_VQ *Vq, uint16_t *HeadOut, uint32_t *WrittenLenOut);

#endif /* LIBERNT_VIOGPU3D_VIRTIO_PCI_H */
