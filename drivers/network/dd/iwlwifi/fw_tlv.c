/*
 * PROJECT:     LiberNT Intel Wi-Fi 6/6E/7 (iwlwifi) Core Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel AX200/AX210/BE200 TLV firmware container parser and TFH DMA core
 */

#include <string.h>
#include "iwlwifi.h"

static uint32_t IwlRd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int IwlIsSupportedPciDevice(uint16_t VendorId, uint16_t DeviceId)
{
    if (VendorId != IWL_PCI_VENDOR_INTEL)
        return 0;
    switch (DeviceId)
    {
        case IWL_DEV_AX200:
        case IWL_DEV_AX210:
        case IWL_DEV_BE200:
        case IWL_DEV_AX211_ADL:
        case IWL_DEV_AX211_RPL:
            return 1;
        default:
            return 0;
    }
}

int IwlParseTlvFirmware(const uint8_t *Data, size_t Len, IWL_FW_SUMMARY *Out)
{
    size_t Pos = 72U; /* 4 zero + 4 magic + 64 human-readable header = 72 bytes */

    if (!Data || !Out || Len < 72U)
        return 0;

    /* Intel TLV container starts with 4 zero bytes + 4-byte IWL_TLV_UCODE_MAGIC */
    if (IwlRd32(Data) != 0U || IwlRd32(Data + 4U) != IWL_TLV_UCODE_MAGIC)
        return 0;

    memset(Out, 0, sizeof(*Out));
    Out->BuildVer = IwlRd32(Data + 68U);

    while (Pos + 8U <= Len)
    {
        uint32_t TlvType = IwlRd32(Data + Pos);
        uint32_t TlvLen  = IwlRd32(Data + Pos + 4U);
        size_t AlignedLen = ((size_t)TlvLen + 3U) & ~(size_t)3U;

        Pos += 8U;
        if (Pos + AlignedLen > Len || Pos + AlignedLen < Pos)
            return 0;

        if (TlvType == IWL_UCODE_TLV_SEC_RT)        Out->RtSections++;
        else if (TlvType == IWL_UCODE_TLV_SEC_INIT) Out->InitSections++;
        else if (TlvType == IWL_UCODE_TLV_CAPA)     Out->HasCapaTlv = 1U;
        else if (TlvType == IWL_UCODE_TLV_API)      Out->HasApiTlv = 1U;

        Pos += AlignedLen;
    }
    return (Pos == Len) ? 1 : 0;
}

int IwlTfhBuildTfd(IWL_TFH_TFD *Tfd, const uint64_t *Addrs, const uint16_t *Lens, uint16_t Count)
{
    uint16_t i;

    if (!Tfd || !Addrs || !Lens || Count == 0U || Count > IWL_TFH_MAX_TBS)
        return 0;

    memset(Tfd, 0, sizeof(*Tfd));
    Tfd->NumTbs = Count;
    for (i = 0; i < Count; ++i)
    {
        if (Addrs[i] == 0ULL || Lens[i] == 0U)
            return 0;
        Tfd->Tbs[i].Addr = Addrs[i];
        Tfd->Tbs[i].TbLen = Lens[i];
    }
    return 1;
}
