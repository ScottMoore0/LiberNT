/*
 * PROJECT:     LiberNT USB4 / Thunderbolt Native Host Interface Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room USB4 §6.4 control-channel packet framing, CRC-32C, and NHI ring core
 */

#ifndef LIBERNT_USB4NHI_H
#define LIBERNT_USB4NHI_H

#include <stdint.h>
#include <stddef.h>

#define USB4_PDF_READ_REQ       1U
#define USB4_PDF_WRITE_REQ      2U
#define USB4_PDF_NOTIFICATION   3U

#define USB4_CS_PATH            0U
#define USB4_CS_ADAPTER         1U
#define USB4_CS_ROUTER          2U
#define USB4_CS_COUNTERS        3U

typedef struct _USB4_CFG_REQ_PKT
{
    uint32_t RouteHi;
    uint32_t RouteLo;
    uint32_t HeaderWord;
    uint32_t Crc32c;
} USB4_CFG_REQ_PKT;

uint32_t Usb4Crc32c(const uint8_t *Data, size_t Len);
int Usb4BuildReadReq(uint64_t RouteString, uint8_t ConfigSpace, uint8_t AdapterNum,
                     uint16_t OffsetDwords, uint8_t LengthDwords, uint8_t SeqNum,
                     USB4_CFG_REQ_PKT *Out);
int Usb4VerifyCfgPacket(const USB4_CFG_REQ_PKT *Pkt);

#endif /* LIBERNT_USB4NHI_H */
