/*
 * PROJECT:     LiberNT IOMMU ACPI Table Parser
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel VT-d DMAR (DRHD) and AMD-Vi IVRS (IVHD) table parser
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include <libernt/drivers/iommu.h>

static uint16_t IommuLe16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t IommuLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t IommuLe64(const uint8_t *p)
{
    return (uint64_t)IommuLe32(p) | ((uint64_t)IommuLe32(p + 4) << 32);
}

int IommuVerifyAcpiChecksum(const uint8_t *Table, size_t Length)
{
    uint8_t Sum = 0;
    size_t i;
    if (!Table || Length < 36) return 0;
    for (i = 0; i < Length; ++i)
        Sum = (uint8_t)(Sum + Table[i]);
    return Sum == 0;
}

int IommuParseDmarTable(const uint8_t *Table, size_t Length, IOMMU_TOPOLOGY *Out)
{
    uint32_t TableLen;
    size_t Pos = 48; /* Standard ACPI header (36) + DMAR fixed fields (12) */

    if (!Table || !Out || Length < 48) return 0;
    if (memcmp(Table, "DMAR", 4) != 0) return 0;
    TableLen = IommuLe32(Table + 4);
    if (TableLen < 48 || TableLen > Length) return 0;
    if (!IommuVerifyAcpiChecksum(Table, TableLen)) return 0;

    memset(Out, 0, sizeof(*Out));
    Out->Type = IOMMU_TYPE_INTEL_VTD;
    Out->HostAddressWidth = (uint8_t)(Table[36] + 1U);

    while (Pos + 4 <= TableLen)
    {
        uint16_t SubType = IommuLe16(Table + Pos);
        uint16_t SubLen  = IommuLe16(Table + Pos + 2);
        if (SubLen < 4 || SubLen > TableLen - Pos) return 0;
        /* Type 0 = DRHD (DMA Remapping Hardware Unit Definition, >= 16 bytes) */
        if (SubType == 0 && SubLen >= 16 && Out->UnitCount < IOMMU_MAX_UNITS)
        {
            IOMMU_HW_UNIT *U = &Out->Units[Out->UnitCount++];
            U->Type = IOMMU_TYPE_INTEL_VTD;
            U->Flags = Table[Pos + 4];
            U->PciSegment = IommuLe16(Table + Pos + 6);
            U->RegisterBase = IommuLe64(Table + Pos + 8);
        }
        Pos += SubLen;
    }
    return 1;
}

int IommuParseIvrsTable(const uint8_t *Table, size_t Length, IOMMU_TOPOLOGY *Out)
{
    uint32_t TableLen;
    size_t Pos = 48; /* ACPI header (36) + IVinfo (4) + Reserved (8) */

    if (!Table || !Out || Length < 48) return 0;
    if (memcmp(Table, "IVRS", 4) != 0) return 0;
    TableLen = IommuLe32(Table + 4);
    if (TableLen < 48 || TableLen > Length) return 0;
    if (!IommuVerifyAcpiChecksum(Table, TableLen)) return 0;

    memset(Out, 0, sizeof(*Out));
    Out->Type = IOMMU_TYPE_AMD_VI;
    Out->HostAddressWidth = (uint8_t)((IommuLe32(Table + 36) >> 15) & 0x7FU);

    while (Pos + 4 <= TableLen)
    {
        uint8_t SubType = Table[Pos];
        uint16_t SubLen = IommuLe16(Table + Pos + 2);
        if (SubLen < 4 || SubLen > TableLen - Pos) return 0;
        /* IVHD types 0x10, 0x11, 0x40 (>= 24 bytes: RegBase at +8, PciSeg at +16) */
        if ((SubType == 0x10 || SubType == 0x11 || SubType == 0x40) &&
            SubLen >= 24 && Out->UnitCount < IOMMU_MAX_UNITS)
        {
            IOMMU_HW_UNIT *U = &Out->Units[Out->UnitCount++];
            U->Type = IOMMU_TYPE_AMD_VI;
            U->Flags = Table[Pos + 1];
            U->RegisterBase = IommuLe64(Table + Pos + 8);
            U->PciSegment = IommuLe16(Table + Pos + 16);
        }
        Pos += SubLen;
    }
    return 1;
}
