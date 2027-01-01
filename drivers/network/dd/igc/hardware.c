/*
 * PROJECT:     LiberNT Intel I225/I226 2.5GbE NDIS 6.20 Miniport Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel I225/I226 hardware helpers
 */

#include <string.h>
#include "igc.h"

int IgcIsSupportedDeviceId(uint16_t VendorId, uint16_t DeviceId)
{
    if (VendorId != IGC_PCI_VENDOR_INTEL)
        return 0;
    switch (DeviceId)
    {
        case IGC_DEV_ID_I225_LM:
        case IGC_DEV_ID_I225_V:
        case IGC_DEV_ID_I226_LM:
        case IGC_DEV_ID_I226_V:
        case IGC_DEV_ID_I226_IT:
        case IGC_DEV_ID_I226_LMVP:
            return 1;
        default:
            return 0;
    }
}

void IgcDecodeLinkStatus(uint32_t StatusReg, IGC_LINK_STATE *Out)
{
    if (!Out)
        return;
    memset(Out, 0, sizeof(*Out));
    Out->LinkUp = (StatusReg & IGC_STATUS_LU) ? 1U : 0U;
    if (!Out->LinkUp)
        return;
    Out->FullDuplex = (StatusReg & IGC_STATUS_FD) ? 1U : 0U;
    if (StatusReg & IGC_STATUS_SPEED_2500)
        Out->SpeedMbps = 2500U;
    else if ((StatusReg & IGC_STATUS_SPEED_MASK) == IGC_STATUS_SPEED_1000)
        Out->SpeedMbps = 1000U;
    else if ((StatusReg & IGC_STATUS_SPEED_MASK) == IGC_STATUS_SPEED_100)
        Out->SpeedMbps = 100U;
    else
        Out->SpeedMbps = 10U;
}

void IgcExtractMacFromRalRah(uint32_t Ral0, uint32_t Rah0, uint8_t MacOut[6])
{
    if (!MacOut)
        return;
    MacOut[0] = (uint8_t)(Ral0 & 0xFFU);
    MacOut[1] = (uint8_t)((Ral0 >> 8) & 0xFFU);
    MacOut[2] = (uint8_t)((Ral0 >> 16) & 0xFFU);
    MacOut[3] = (uint8_t)((Ral0 >> 24) & 0xFFU);
    MacOut[4] = (uint8_t)(Rah0 & 0xFFU);
    MacOut[5] = (uint8_t)((Rah0 >> 8) & 0xFFU);
}

int IgcBuildAdvTxDesc(IGC_ADV_TX_DESC *Desc, uint64_t DmaAddr, uint32_t FrameLen, uint32_t EnableIpv4Csum)
{
    if (!Desc || DmaAddr == 0ULL || FrameLen < 14U || FrameLen > 16384U)
        return 0;
    Desc->BufferAddr = DmaAddr;
    Desc->CmdTypeLen = (FrameLen & 0xFFFFU) | IGC_TXD_DTYP_ADV_DATA | IGC_TXD_DCMD_DEXT |
                       IGC_TXD_CMD_EOP | IGC_TXD_CMD_IFCS | IGC_TXD_CMD_RS;
    Desc->OlinfoStatus = (FrameLen << 14) | (EnableIpv4Csum ? (1U << 8) : 0U);
    return 1;
}
