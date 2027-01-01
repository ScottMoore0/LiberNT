/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OASIS VirtIO 1.2 PCI COMMON_CFG state machine & NOTIFY_CFG doorbell helper
 */

#include <string.h>
#include "virtio_mmio_hw.h"

int VirtioPciHwReset(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops)
{
    uint32_t Spin;
    uint8_t Bar;
    uint32_t Base;

    if (!Caps || !Caps->CommonCfg.Present || !Ops || !Ops->Read8 || !Ops->Write8)
        return 0;

    Bar = Caps->CommonCfg.Bar;
    Base = Caps->CommonCfg.Offset;
    Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, 0U);
    for (Spin = 0; Spin < 1000U; ++Spin)
    {
        if (Ops->Read8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS) == 0U)
            return 1;
    }
    return 0;
}

int VirtioPciHwNegotiateFeatures(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                                 uint64_t DriverFeatures, uint64_t *NegotiatedOut)
{
    uint8_t Bar;
    uint32_t Base;
    uint32_t DevLo, DevHi;
    uint64_t DevFeat, FinalFeat;
    uint8_t Status;

    if (!Caps || !Caps->CommonCfg.Present || !Ops ||
        !Ops->Read8 || !Ops->Read32 || !Ops->Write8 || !Ops->Write32)
        return 0;

    Bar = Caps->CommonCfg.Bar;
    Base = Caps->CommonCfg.Offset;

    /* VirtIO 1.2 §3.1.1: ACKNOWLEDGE then DRIVER */
    Status = VIRTIO_STATUS_ACKNOWLEDGE;
    Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, Status);
    Status |= VIRTIO_STATUS_DRIVER;
    Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, Status);

    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_FEAT_SEL, 0U);
    DevLo = Ops->Read32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_FEAT);
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_FEAT_SEL, 1U);
    DevHi = Ops->Read32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_FEAT);
    DevFeat = (uint64_t)DevLo | ((uint64_t)DevHi << 32);

    FinalFeat = DevFeat & (DriverFeatures | VIRTIO_F_VERSION_1);
    if ((FinalFeat & VIRTIO_F_VERSION_1) == 0ULL)
    {
        Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, VIRTIO_STATUS_FAILED);
        return 0;
    }

    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DRV_FEAT_SEL, 0U);
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DRV_FEAT, (uint32_t)(FinalFeat & 0xFFFFFFFFULL));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DRV_FEAT_SEL, 1U);
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DRV_FEAT, (uint32_t)(FinalFeat >> 32));

    Status |= VIRTIO_STATUS_FEATURES_OK;
    Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, Status);
    if ((Ops->Read8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS) & VIRTIO_STATUS_FEATURES_OK) == 0U)
        return 0;

    if (NegotiatedOut)
        *NegotiatedOut = FinalFeat;
    return 1;
}

int VirtioPciHwEnableQueue(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                           uint16_t QueueIndex, uint16_t DesiredSize,
                           uint64_t DescPa, uint64_t AvailPa, uint64_t UsedPa,
                           VIRTIO_QUEUE_HW_CONFIG *CfgOut)
{
    uint8_t Bar;
    uint32_t Base;
    uint16_t MaxQueues, MaxSize, UseSize, NotifyOff;

    if (!Caps || !Caps->CommonCfg.Present || !Caps->NotifyCfg.Present ||
        !Ops || !Ops->Read16 || !Ops->Write16 || !Ops->Write32 || !CfgOut ||
        DesiredSize == 0U || DescPa == 0ULL || AvailPa == 0ULL || UsedPa == 0ULL)
        return 0;

    Bar = Caps->CommonCfg.Bar;
    Base = Caps->CommonCfg.Offset;

    MaxQueues = Ops->Read16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_NUM_QUEUES);
    if (QueueIndex >= MaxQueues)
        return 0;

    Ops->Write16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_SELECT, QueueIndex);
    MaxSize = Ops->Read16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_SIZE);
    if (MaxSize == 0U)
        return 0;

    UseSize = (DesiredSize < MaxSize) ? DesiredSize : MaxSize;
    Ops->Write16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_SIZE, UseSize);
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DESC_LO, (uint32_t)(DescPa & 0xFFFFFFFFULL));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DESC_HI, (uint32_t)(DescPa >> 32));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DRV_LO, (uint32_t)(AvailPa & 0xFFFFFFFFULL));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DRV_HI, (uint32_t)(AvailPa >> 32));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DEV_LO, (uint32_t)(UsedPa & 0xFFFFFFFFULL));
    Ops->Write32(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_DEV_HI, (uint32_t)(UsedPa >> 32));

    NotifyOff = Ops->Read16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_NOTIFY_OFF);
    Ops->Write16(Ops->Ctx, Bar, Base + VIRTIO_COMMON_Q_ENABLE, 1U);

    CfgOut->QueueIndex = QueueIndex;
    CfgOut->QueueSize = UseSize;
    CfgOut->NotifyOff = NotifyOff;
    CfgOut->DoorbellOffset = Caps->NotifyCfg.Offset + ((uint32_t)NotifyOff * Caps->NotifyOffMultiplier);
    return 1;
}

int VirtioPciHwSetDriverOk(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops)
{
    uint8_t Bar;
    uint32_t Base;
    uint8_t Status;

    if (!Caps || !Caps->CommonCfg.Present || !Ops || !Ops->Read8 || !Ops->Write8)
        return 0;

    Bar = Caps->CommonCfg.Bar;
    Base = Caps->CommonCfg.Offset;
    Status = Ops->Read8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS);
    if ((Status & VIRTIO_STATUS_FEATURES_OK) == 0U)
        return 0;
    Status |= VIRTIO_STATUS_DRIVER_OK;
    Ops->Write8(Ops->Ctx, Bar, Base + VIRTIO_COMMON_DEV_STATUS, Status);
    return 1;
}

int VirtioPciHwRingDoorbell(const VIRTIO_PCI_CAPS *Caps, const VIRTIO_MMIO_OPS *Ops,
                            const VIRTIO_QUEUE_HW_CONFIG *QueueCfg)
{
    if (!Caps || !Caps->NotifyCfg.Present || !Ops || !Ops->Write16 || !QueueCfg)
        return 0;
    if (QueueCfg->DoorbellOffset < Caps->NotifyCfg.Offset ||
        QueueCfg->DoorbellOffset + 2U > Caps->NotifyCfg.Offset + Caps->NotifyCfg.Length)
        return 0;

    Ops->Write16(Ops->Ctx, Caps->NotifyCfg.Bar, QueueCfg->DoorbellOffset, QueueCfg->QueueIndex);
    return 1;
}
