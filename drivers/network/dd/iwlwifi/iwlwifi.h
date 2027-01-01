/*
 * PROJECT:     LiberNT Intel Wi-Fi 6/6E/7 (iwlwifi) Core Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel AX200/AX210/BE200 TLV firmware container parser and TFH DMA core
 */

#ifndef LIBERNT_IWLWIFI_H
#define LIBERNT_IWLWIFI_H

#include <stdint.h>
#include <stddef.h>

#define IWL_PCI_VENDOR_INTEL    0x8086U
#define IWL_DEV_AX200           0x2723U
#define IWL_DEV_AX210           0x2725U
#define IWL_DEV_BE200           0x272BU
#define IWL_DEV_AX211_ADL       0x51F0U
#define IWL_DEV_AX211_RPL       0x51F1U

/* Intel TLV firmware container magic ("IWL\n" = 0x0A4C5749 LE) */
#define IWL_TLV_UCODE_MAGIC     0x0A4C5749U
#define IWL_UCODE_TLV_SEC_RT    19U
#define IWL_UCODE_TLV_SEC_INIT  20U
#define IWL_UCODE_TLV_CAPA      29U
#define IWL_UCODE_TLV_API       30U

#define IWL_TFH_MAX_TBS         20U
#define IWL_TFH_RING_SIZE       64U

#pragma pack(push, 1)
typedef struct _IWL_TFH_TB
{
    uint64_t Addr;
    uint16_t TbLen;
} IWL_TFH_TB;

typedef struct _IWL_TFH_TFD
{
    uint16_t NumTbs;
    IWL_TFH_TB Tbs[IWL_TFH_MAX_TBS];
} IWL_TFH_TFD;
#pragma pack(pop)

typedef struct _IWL_FW_SUMMARY
{
    uint32_t BuildVer;
    uint32_t RtSections;
    uint32_t InitSections;
    uint32_t HasCapaTlv;
    uint32_t HasApiTlv;
} IWL_FW_SUMMARY;

int IwlIsSupportedPciDevice(uint16_t VendorId, uint16_t DeviceId);
int IwlParseTlvFirmware(const uint8_t *Data, size_t Len, IWL_FW_SUMMARY *Out);
int IwlTfhBuildTfd(IWL_TFH_TFD *Tfd, const uint64_t *Addrs, const uint16_t *Lens, uint16_t Count);

#endif /* LIBERNT_IWLWIFI_H */
