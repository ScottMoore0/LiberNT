/*
 * PROJECT:     LiberNT USB4 / Thunderbolt Native Host Interface Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room USB4 §6.4 control-channel packet framing, CRC-32C, and NHI ring core
 */

#include <string.h>
#include "usb4nhi.h"

uint32_t Usb4Crc32c(const uint8_t *Data, size_t Len)
{
    uint32_t Crc = 0xFFFFFFFFU;
    size_t i, b;

    if (!Data)
        return 0;
    for (i = 0; i < Len; ++i)
    {
        Crc ^= Data[i];
        for (b = 0; b < 8U; ++b)
            Crc = (Crc >> 1) ^ (0x82F63B78U & (0U - (Crc & 1U)));
    }
    return ~Crc;
}

int Usb4BuildReadReq(uint64_t RouteString, uint8_t ConfigSpace, uint8_t AdapterNum,
                     uint16_t OffsetDwords, uint8_t LengthDwords, uint8_t SeqNum,
                     USB4_CFG_REQ_PKT *Out)
{
    if (!Out || ConfigSpace > USB4_CS_COUNTERS || LengthDwords == 0U || LengthDwords > 60U)
        return 0;

    Out->RouteHi = (uint32_t)(RouteString >> 32);
    Out->RouteLo = (uint32_t)(RouteString & 0xFFFFFFFFULL);
    Out->HeaderWord = ((uint32_t)(OffsetDwords & 0x1FFFU)) |
                      ((uint32_t)(LengthDwords & 0x3FU) << 13) |
                      ((uint32_t)(AdapterNum & 0x3FU) << 19) |
                      ((uint32_t)(ConfigSpace & 0x03U) << 25) |
                      ((uint32_t)(SeqNum & 0x03U) << 27);
    Out->Crc32c = Usb4Crc32c((const uint8_t *)Out, 12U);
    return 1;
}

int Usb4VerifyCfgPacket(const USB4_CFG_REQ_PKT *Pkt)
{
    if (!Pkt)
        return 0;
    return (Usb4Crc32c((const uint8_t *)Pkt, 12U) == Pkt->Crc32c) ? 1 : 0;
}
