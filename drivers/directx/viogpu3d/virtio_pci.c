/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OASIS VirtIO 1.2 PCI modern capability parser & split-virtqueue transport
 */

#include <string.h>
#include "virtio_pci.h"

static uint32_t RdLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int VirtioPciParseConfigCaps(const uint8_t *PciCfg, size_t CfgLen, VIRTIO_PCI_CAPS *Out)
{
    uint8_t Ptr;
    uint32_t Guard = 0;

    if (!PciCfg || !Out || CfgLen < 64U)
        return 0;

    memset(Out, 0, sizeof(*Out));
    /* PCI Status bit 4 = Capabilities List */
    if ((PciCfg[0x06U] & 0x10U) == 0U)
        return 0;

    Ptr = PciCfg[0x34U] & 0xFCU;
    while (Ptr >= 0x40U && (size_t)Ptr + 16U <= CfgLen && Guard < 48U)
    {
        uint8_t CapId = PciCfg[Ptr + 0U];
        uint8_t Next  = PciCfg[Ptr + 1U] & 0xFCU;
        uint8_t CapLen = PciCfg[Ptr + 2U];

        if (CapId == PCI_CAP_ID_VNDR && CapLen >= 16U && (size_t)Ptr + CapLen <= CfgLen)
        {
            uint8_t CfgType = PciCfg[Ptr + 3U];
            uint8_t Bar     = PciCfg[Ptr + 4U];
            uint32_t Off    = RdLe32(PciCfg + Ptr + 8U);
            uint32_t Len    = RdLe32(PciCfg + Ptr + 12U);
            VIRTIO_PCI_CAP_LOC *Slot = NULL;

            if (CfgType == VIRTIO_PCI_CAP_COMMON_CFG)      Slot = &Out->CommonCfg;
            else if (CfgType == VIRTIO_PCI_CAP_NOTIFY_CFG) Slot = &Out->NotifyCfg;
            else if (CfgType == VIRTIO_PCI_CAP_ISR_CFG)    Slot = &Out->IsrCfg;
            else if (CfgType == VIRTIO_PCI_CAP_DEVICE_CFG) Slot = &Out->DeviceCfg;

            if (Slot && !Slot->Present && Bar < 6U)
            {
                Slot->Present = 1U;
                Slot->Bar = Bar;
                Slot->Offset = Off;
                Slot->Length = Len;
                if (CfgType == VIRTIO_PCI_CAP_NOTIFY_CFG && CapLen >= 20U)
                    Out->NotifyOffMultiplier = RdLe32(PciCfg + Ptr + 16U);
            }
        }
        if (Next == 0U || Next == Ptr)
            break;
        Ptr = Next;
        Guard++;
    }

    return (Out->CommonCfg.Present && Out->NotifyCfg.Present) ? 1 : 0;
}

int VirtioVqInit(VIOGPU_SPLIT_VQ *Vq, uint16_t Size)
{
    uint16_t i;

    if (!Vq || Size < 2U || Size > VIOGPU_RING_SIZE || (Size & (Size - 1U)) != 0U)
        return 0;

    memset(Vq, 0, sizeof(*Vq));
    Vq->QueueSize = Size;
    Vq->NumFree = Size;
    Vq->FreeHead = 0;
    for (i = 0; i < Size - 1U; ++i)
        Vq->Desc[i].Next = (uint16_t)(i + 1U);
    Vq->Desc[Size - 1U].Next = 0xFFFFU;
    return 1;
}

int VirtioVqSubmitReqResp(VIOGPU_SPLIT_VQ *Vq, uint64_t ReqPa, uint32_t ReqLen,
                          uint64_t RespPa, uint32_t RespLen, uint16_t *HeadOut)
{
    uint16_t D0, D1;

    if (!Vq || Vq->NumFree < 2U || ReqLen == 0U || RespLen == 0U)
        return 0;

    D0 = Vq->FreeHead;
    D1 = Vq->Desc[D0].Next;
    Vq->FreeHead = Vq->Desc[D1].Next;
    Vq->NumFree = (uint16_t)(Vq->NumFree - 2U);

    Vq->Desc[D0].Addr = ReqPa;
    Vq->Desc[D0].Len = ReqLen;
    Vq->Desc[D0].Flags = VRING_DESC_F_NEXT;
    Vq->Desc[D0].Next = D1;

    Vq->Desc[D1].Addr = RespPa;
    Vq->Desc[D1].Len = RespLen;
    Vq->Desc[D1].Flags = VRING_DESC_F_WRITE;
    Vq->Desc[D1].Next = 0xFFFFU;

    Vq->Avail.Ring[Vq->Avail.Idx & (Vq->QueueSize - 1U)] = D0;
    Vq->Avail.Idx++;
    if (HeadOut)
        *HeadOut = D0;
    return 1;
}

int VirtioVqCompleteOne(VIOGPU_SPLIT_VQ *Vq, uint16_t *HeadOut, uint32_t *WrittenLenOut)
{
    uint16_t Slot;
    uint16_t Head, Second;

    if (!Vq || Vq->LastUsedIdx == Vq->Used.Idx)
        return 0;

    Slot = (uint16_t)(Vq->LastUsedIdx & (Vq->QueueSize - 1U));
    Head = (uint16_t)Vq->Used.Ring[Slot].Id;
    if (Head >= Vq->QueueSize)
        return 0;

    if (HeadOut)
        *HeadOut = Head;
    if (WrittenLenOut)
        *WrittenLenOut = Vq->Used.Ring[Slot].Len;

    /* Reclaim 2-descriptor chain back onto free list */
    Second = Vq->Desc[Head].Next;
    if (Second < Vq->QueueSize)
    {
        Vq->Desc[Second].Next = Vq->FreeHead;
        Vq->FreeHead = Head;
        Vq->NumFree = (uint16_t)(Vq->NumFree + 2U);
    }
    Vq->LastUsedIdx++;
    return 1;
}

int VirtioPciReadBarAddress(const uint8_t *PciCfg, size_t CfgLen, uint8_t Bar,
                            uint64_t *AddrOut, int *Is64BitOut)
{
    uint32_t Lo;
    uint32_t Hi = 0;
    uint32_t Type;
    uint64_t Addr;

    if (!PciCfg || !AddrOut || Bar >= 6U || CfgLen < 0x28U)
        return 0;

    Lo = RdLe32(PciCfg + 0x10U + (size_t)Bar * 4U);
    if ((Lo & 0x01U) != 0U)
        return 0;

    Type = (Lo >> 1U) & 0x03U;
    if (Type == 0x02U)
    {
        if (Bar >= 5U)
            return 0;
        Hi = RdLe32(PciCfg + 0x10U + (size_t)(Bar + 1U) * 4U);
        Addr = ((uint64_t)Hi << 32) | (uint64_t)(Lo & ~0x0FU);
        if (Is64BitOut)
            *Is64BitOut = 1;
    }
    else if (Type == 0x00U)
    {
        Addr = (uint64_t)(Lo & ~0x0FU);
        if (Is64BitOut)
            *Is64BitOut = 0;
    }
    else
    {
        return 0;
    }

    if (Addr == 0ULL)
        return 0;

    *AddrOut = Addr;
    return 1;
}

int VirtioVqComputeNotifyOffset(const VIRTIO_PCI_CAPS *Caps, uint16_t QueueNotifyOff,
                                uint32_t *OffsetOut)
{
    uint64_t Rel;
    uint64_t Total;

    if (!Caps || !OffsetOut || !Caps->NotifyCfg.Present || Caps->NotifyCfg.Length < 2U)
        return 0;

    Rel = (uint64_t)QueueNotifyOff * (uint64_t)Caps->NotifyOffMultiplier;
    if (Rel + 2ULL > (uint64_t)Caps->NotifyCfg.Length)
        return 0;

    Total = (uint64_t)Caps->NotifyCfg.Offset + Rel;
    if (Total > 0xFFFFFFFFULL - 2ULL)
        return 0;

    *OffsetOut = (uint32_t)Total;
    return 1;
}
