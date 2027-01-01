/*
 * PROJECT:     LiberNT Intel I225/I226 2.5GbE NDIS 6.20 Miniport Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel Foxville I225/I226 register, descriptor, and link-speed core
 */

#ifndef LIBERNT_IGC_H
#define LIBERNT_IGC_H

#include <stdint.h>
#include <stddef.h>

#define IGC_PCI_VENDOR_INTEL    0x8086U
#define IGC_DEV_ID_I225_LM      0x15F2U
#define IGC_DEV_ID_I225_V       0x15F3U
#define IGC_DEV_ID_I226_LM      0x125BU
#define IGC_DEV_ID_I226_V       0x125CU
#define IGC_DEV_ID_I226_IT      0x125DU
#define IGC_DEV_ID_I226_LMVP    0x5502U

/* Intel I225/I226 MMIO Register Offsets */
#define IGC_REG_CTRL            0x00000U
#define IGC_REG_STATUS          0x00008U
#define IGC_REG_CTRL_EXT        0x00018U
#define IGC_REG_RCTL            0x00100U
#define IGC_REG_TCTL            0x00400U
#define IGC_REG_RAL0            0x05400U
#define IGC_REG_RAH0            0x05404U

#define IGC_STATUS_FD           (1U << 0)
#define IGC_STATUS_LU           (1U << 1)
#define IGC_STATUS_SPEED_MASK   (3U << 6)
#define IGC_STATUS_SPEED_10     (0U << 6)
#define IGC_STATUS_SPEED_100    (1U << 6)
#define IGC_STATUS_SPEED_1000   (2U << 6)
#define IGC_STATUS_SPEED_2500   (1U << 10)

#define IGC_TXD_CMD_EOP         (1U << 24)
#define IGC_TXD_CMD_IFCS        (1U << 25)
#define IGC_TXD_CMD_RS          (1U << 27)
#define IGC_TXD_DTYP_ADV_DATA   (3U << 20)
#define IGC_TXD_DCMD_DEXT       (1U << 29)

typedef struct _IGC_ADV_TX_DESC
{
    uint64_t BufferAddr;
    uint32_t CmdTypeLen;
    uint32_t OlinfoStatus;
} IGC_ADV_TX_DESC;

typedef struct _IGC_LINK_STATE
{
    uint32_t LinkUp;
    uint32_t FullDuplex;
    uint32_t SpeedMbps;
} IGC_LINK_STATE;

int IgcIsSupportedDeviceId(uint16_t VendorId, uint16_t DeviceId);
void IgcDecodeLinkStatus(uint32_t StatusReg, IGC_LINK_STATE *Out);
void IgcExtractMacFromRalRah(uint32_t Ral0, uint32_t Rah0, uint8_t MacOut[6]);
int IgcBuildAdvTxDesc(IGC_ADV_TX_DESC *Desc, uint64_t DmaAddr, uint32_t FrameLen, uint32_t EnableIpv4Csum);

#endif /* LIBERNT_IGC_H */
