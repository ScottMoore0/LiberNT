/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 1.2 PCI modern capability & split-virtqueue transport tests
 */

#include <hostcheck.h>
#include <string.h>
#include "virtio_pci.h"

static void Put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU); p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

int main(void)
{
    uint8_t PciCfg[256];
    VIRTIO_PCI_CAPS Caps;
    VIOGPU_SPLIT_VQ Vq;
    uint16_t Head = 0, DoneHead = 0;
    uint32_t DoneLen = 0;

    memset(PciCfg, 0, sizeof(PciCfg));
    PciCfg[0x06U] = 0x10U; /* Capabilities list present */
    PciCfg[0x34U] = 0x40U;

    /* Common cfg at 0x40 -> BAR 4 offset 0x0000 len 0x1000 */
    PciCfg[0x40] = PCI_CAP_ID_VNDR; PciCfg[0x41] = 0x50; PciCfg[0x42] = 16;
    PciCfg[0x43] = VIRTIO_PCI_CAP_COMMON_CFG; PciCfg[0x44] = 4;
    Put32(PciCfg + 0x48, 0x0000); Put32(PciCfg + 0x4C, 0x1000);

    /* Notify cfg at 0x50 -> BAR 4 offset 0x1000 len 0x1000 mult=4 */
    PciCfg[0x50] = PCI_CAP_ID_VNDR; PciCfg[0x51] = 0x64; PciCfg[0x52] = 20;
    PciCfg[0x53] = VIRTIO_PCI_CAP_NOTIFY_CFG; PciCfg[0x54] = 4;
    Put32(PciCfg + 0x58, 0x1000); Put32(PciCfg + 0x5C, 0x1000); Put32(PciCfg + 0x60, 4);

    /* Device cfg at 0x64 -> BAR 4 offset 0x2000 len 0x100 */
    PciCfg[0x64] = PCI_CAP_ID_VNDR; PciCfg[0x65] = 0x00; PciCfg[0x66] = 16;
    PciCfg[0x67] = VIRTIO_PCI_CAP_DEVICE_CFG; PciCfg[0x68] = 4;
    Put32(PciCfg + 0x6C, 0x2000); Put32(PciCfg + 0x70, 0x0100);

    HOST_CHECK(VirtioPciParseConfigCaps(PciCfg, sizeof(PciCfg), &Caps) == 1);
    HOST_CHECK(Caps.CommonCfg.Present && Caps.CommonCfg.Bar == 4 && Caps.CommonCfg.Offset == 0);
    HOST_CHECK(Caps.NotifyCfg.Present && Caps.NotifyOffMultiplier == 4);
    HOST_CHECK(Caps.DeviceCfg.Present && Caps.DeviceCfg.Offset == 0x2000);

    HOST_CHECK(VirtioVqInit(&Vq, 16) == 1);
    HOST_CHECK(Vq.NumFree == 16);
    HOST_CHECK(VirtioVqSubmitReqResp(&Vq, 0x10000ULL, 40, 0x11000ULL, 24, &Head) == 1);
    HOST_CHECK(Head == 0 && Vq.NumFree == 14 && Vq.Avail.Idx == 1);

    /* Simulate device completing descriptor chain */
    Vq.Used.Ring[0].Id = Head;
    Vq.Used.Ring[0].Len = 24;
    Vq.Used.Idx = 1;
    HOST_CHECK(VirtioVqCompleteOne(&Vq, &DoneHead, &DoneLen) == 1);
    HOST_CHECK(DoneHead == 0 && DoneLen == 24 && Vq.NumFree == 16);

    {
        uint64_t BarAddr = 0;
        int Is64 = -1;
        uint32_t NotifyOff = 0;

        Put32(PciCfg + 0x10U, 0xFE000000U);
        Put32(PciCfg + 0x14U, 0x0000C001U);
        Put32(PciCfg + 0x20U, 0xFE80000CU);
        Put32(PciCfg + 0x24U, 0x00000001U);

        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 0, &BarAddr, &Is64) == 1);
        HOST_CHECK(BarAddr == 0xFE000000ULL && Is64 == 0);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 1, &BarAddr, &Is64) == 0);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 4, &BarAddr, &Is64) == 1);
        HOST_CHECK(BarAddr == 0x00000001FE800000ULL && Is64 == 1);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 5, &BarAddr, &Is64) == 0);
        Put32(PciCfg + 0x24U, 0xFE900004U);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 5, &BarAddr, &Is64) == 0);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, sizeof(PciCfg), 6, &BarAddr, &Is64) == 0);
        HOST_CHECK(VirtioPciReadBarAddress(PciCfg, 0x20U, 0, &BarAddr, &Is64) == 0);

        HOST_CHECK(VirtioVqComputeNotifyOffset(&Caps, 0, &NotifyOff) == 1 && NotifyOff == 0x1000U);
        HOST_CHECK(VirtioVqComputeNotifyOffset(&Caps, 2, &NotifyOff) == 1 && NotifyOff == 0x1008U);
        HOST_CHECK(VirtioVqComputeNotifyOffset(&Caps, 1024, &NotifyOff) == 0);
    }

    HOST_CHECK_DONE();
}
