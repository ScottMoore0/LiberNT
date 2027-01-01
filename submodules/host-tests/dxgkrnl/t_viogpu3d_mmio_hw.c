/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO 1.2 PCI COMMON_CFG reset/feature/queue state machine & doorbell tests
 */

#include <hostcheck.h>
#include <string.h>
#include "virtio_mmio_hw.h"

typedef struct _MOCK_VIRTIO_HW
{
    uint32_t DevFeatSel;
    uint32_t DrvFeatSel;
    uint64_t DevFeatures;
    uint64_t DrvFeatures;
    uint16_t NumQueues;
    uint8_t  Status;
    uint16_t QSel;
    uint16_t QSize[2];
    uint16_t QEnable[2];
    uint16_t QNotifyOff[2];
    uint32_t LastDoorbellOff;
    uint16_t LastDoorbellVal;
    uint32_t DoorbellCount;
} MOCK_VIRTIO_HW;

static uint8_t MockRd8(void *Ctx, uint8_t Bar, uint32_t Off)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    (void)Bar;
    if (Off == VIRTIO_COMMON_DEV_STATUS) return H->Status;
    return 0;
}

static uint16_t MockRd16(void *Ctx, uint8_t Bar, uint32_t Off)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    (void)Bar;
    if (Off == VIRTIO_COMMON_NUM_QUEUES) return H->NumQueues;
    if (Off == VIRTIO_COMMON_Q_SIZE) return (H->QSel < 2U) ? H->QSize[H->QSel] : 0U;
    if (Off == VIRTIO_COMMON_Q_NOTIFY_OFF) return (H->QSel < 2U) ? H->QNotifyOff[H->QSel] : 0U;
    return 0;
}

static uint32_t MockRd32(void *Ctx, uint8_t Bar, uint32_t Off)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    (void)Bar;
    if (Off == VIRTIO_COMMON_DEV_FEAT)
        return (H->DevFeatSel == 0U) ? (uint32_t)H->DevFeatures : (uint32_t)(H->DevFeatures >> 32);
    return 0;
}

static void MockWr8(void *Ctx, uint8_t Bar, uint32_t Off, uint8_t Val)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    (void)Bar;
    if (Off == VIRTIO_COMMON_DEV_STATUS) H->Status = Val;
}

static void MockWr16(void *Ctx, uint8_t Bar, uint32_t Off, uint16_t Val)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    if (Bar == 4U && Off >= 0x1000U)
    {
        H->LastDoorbellOff = Off;
        H->LastDoorbellVal = Val;
        H->DoorbellCount++;
        return;
    }
    if (Off == VIRTIO_COMMON_Q_SELECT) H->QSel = Val;
    else if (Off == VIRTIO_COMMON_Q_SIZE && H->QSel < 2U) H->QSize[H->QSel] = Val;
    else if (Off == VIRTIO_COMMON_Q_ENABLE && H->QSel < 2U) H->QEnable[H->QSel] = Val;
}

static void MockWr32(void *Ctx, uint8_t Bar, uint32_t Off, uint32_t Val)
{
    MOCK_VIRTIO_HW *H = (MOCK_VIRTIO_HW *)Ctx;
    (void)Bar;
    if (Off == VIRTIO_COMMON_DEV_FEAT_SEL) H->DevFeatSel = Val;
    else if (Off == VIRTIO_COMMON_DRV_FEAT_SEL) H->DrvFeatSel = Val;
    else if (Off == VIRTIO_COMMON_DRV_FEAT)
    {
        if (H->DrvFeatSel == 0U) H->DrvFeatures = (H->DrvFeatures & 0xFFFFFFFF00000000ULL) | Val;
        else H->DrvFeatures = (H->DrvFeatures & 0xFFFFFFFFULL) | ((uint64_t)Val << 32);
    }
}

int main(void)
{
    VIRTIO_PCI_CAPS Caps;
    MOCK_VIRTIO_HW Hw;
    VIRTIO_MMIO_OPS Ops = { MockRd8, MockRd16, MockRd32, MockWr8, MockWr16, MockWr32, &Hw };
    VIRTIO_QUEUE_HW_CONFIG QCfg;
    uint64_t Negotiated = 0;

    memset(&Caps, 0, sizeof(Caps));
    Caps.CommonCfg.Present = 1U; Caps.CommonCfg.Bar = 4U; Caps.CommonCfg.Offset = 0U; Caps.CommonCfg.Length = 0x100U;
    Caps.NotifyCfg.Present = 1U; Caps.NotifyCfg.Bar = 4U; Caps.NotifyCfg.Offset = 0x1000U; Caps.NotifyCfg.Length = 0x100U;
    Caps.NotifyOffMultiplier = 4U;

    memset(&Hw, 0, sizeof(Hw));
    Hw.Status = 0xFFU;
    Hw.DevFeatures = VIRTIO_F_VERSION_1 | 0x0001ULL | 0x0010ULL; /* VERSION_1 + VIRGL + CONTEXT_INIT */
    Hw.NumQueues = 2U;
    Hw.QSize[0] = 64U; Hw.QNotifyOff[0] = 0U;
    Hw.QSize[1] = 16U; Hw.QNotifyOff[1] = 1U;

    HOST_CHECK(VirtioPciHwReset(&Caps, &Ops) == 1 && Hw.Status == 0U);
    HOST_CHECK(VirtioPciHwNegotiateFeatures(&Caps, &Ops, 0x0001ULL, &Negotiated) == 1);
    HOST_CHECK(Negotiated == (VIRTIO_F_VERSION_1 | 0x0001ULL));
    HOST_CHECK((Hw.Status & VIRTIO_STATUS_FEATURES_OK) != 0U);

    HOST_CHECK(VirtioPciHwEnableQueue(&Caps, &Ops, 0U, 64U, 0x10000ULL, 0x11000ULL, 0x12000ULL, &QCfg) == 1);
    HOST_CHECK(Hw.QEnable[0] == 1U && QCfg.DoorbellOffset == 0x1000U);

    HOST_CHECK(VirtioPciHwEnableQueue(&Caps, &Ops, 1U, 32U, 0x20000ULL, 0x21000ULL, 0x22000ULL, &QCfg) == 1);
    HOST_CHECK(QCfg.QueueSize == 16U && QCfg.DoorbellOffset == 0x1004U); /* clamped to MaxSize, NotifyOff=1 * 4 */

    HOST_CHECK(VirtioPciHwSetDriverOk(&Caps, &Ops) == 1);
    HOST_CHECK((Hw.Status & VIRTIO_STATUS_DRIVER_OK) != 0U);

    HOST_CHECK(VirtioPciHwRingDoorbell(&Caps, &Ops, &QCfg) == 1);
    HOST_CHECK(Hw.DoorbellCount == 1U && Hw.LastDoorbellOff == 0x1004U && Hw.LastDoorbellVal == 1U);

    HOST_CHECK_DONE();
}
