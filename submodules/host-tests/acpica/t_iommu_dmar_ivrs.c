/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify Intel VT-d DMAR and AMD-Vi IVRS ACPI IOMMU table parsing
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "sdk/lib/drivers/iommu/iommu_acpi.c"
#include <hostcheck.h>

static void FixAcpiChecksum(uint8_t *Tbl, size_t Len)
{
    uint8_t Sum = 0;
    size_t i;
    Tbl[9] = 0;
    for (i = 0; i < Len; ++i) Sum = (uint8_t)(Sum + Tbl[i]);
    Tbl[9] = (uint8_t)(0 - Sum);
}

int main(void)
{
    /* 1. Intel VT-d DMAR with 1 DRHD unit */
    {
        uint8_t Dmar[64];
        IOMMU_TOPOLOGY Top;
        memset(Dmar, 0, sizeof(Dmar));
        memcpy(Dmar, "DMAR", 4);
        Dmar[4] = 64; /* Length = 64 */
        Dmar[36] = 38; /* HAW = 39 bits */
        /* DRHD at +48: type=0, len=16, flags=1, seg=0, regbase=0xFED90000 */
        Dmar[48] = 0; Dmar[50] = 16; Dmar[52] = 1;
        Dmar[56] = 0x00; Dmar[57] = 0x00; Dmar[58] = 0xD9; Dmar[59] = 0xFE;
        FixAcpiChecksum(Dmar, sizeof(Dmar));

        HOST_CHECK(IommuParseDmarTable(Dmar, sizeof(Dmar), &Top) == 1);
        HOST_CHECK(Top.Type == IOMMU_TYPE_INTEL_VTD && Top.HostAddressWidth == 39);
        HOST_CHECK(Top.UnitCount == 1 && Top.Units[0].RegisterBase == 0xFED90000ULL);
        /* Corrupt checksum rejected */
        Dmar[9] ^= 1;
        HOST_CHECK(IommuParseDmarTable(Dmar, sizeof(Dmar), &Top) == 0);
    }

    /* 2. AMD-Vi IVRS with 1 IVHD type 0x11 unit */
    {
        uint8_t Ivrs[72];
        IOMMU_TOPOLOGY Top;
        memset(Ivrs, 0, sizeof(Ivrs));
        memcpy(Ivrs, "IVRS", 4);
        Ivrs[4] = 72;
        /* IVHD at +48: type=0x11, flags=0x2, len=24, regbase=0xFD200000, seg=0 */
        Ivrs[48] = 0x11; Ivrs[49] = 0x02; Ivrs[50] = 24;
        Ivrs[56] = 0x00; Ivrs[57] = 0x00; Ivrs[58] = 0x20; Ivrs[59] = 0xFD;
        FixAcpiChecksum(Ivrs, sizeof(Ivrs));

        HOST_CHECK(IommuParseIvrsTable(Ivrs, sizeof(Ivrs), &Top) == 1);
        HOST_CHECK(Top.Type == IOMMU_TYPE_AMD_VI && Top.UnitCount == 1);
        HOST_CHECK(Top.Units[0].RegisterBase == 0xFD200000ULL);
    }

    return HOST_CHECK_DONE();
}
