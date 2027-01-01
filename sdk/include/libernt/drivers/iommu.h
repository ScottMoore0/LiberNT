/*
 * PROJECT:     LiberNT IOMMU ACPI Table Parser
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel VT-d DMAR and AMD-Vi IVRS ACPI hardware unit parser
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LIBERNT_DRIVERS_IOMMU_H_
#define _LIBERNT_DRIVERS_IOMMU_H_

#include <stdint.h>
#include <stddef.h>

#define IOMMU_MAX_UNITS 16U

#define IOMMU_TYPE_INTEL_VTD 1U
#define IOMMU_TYPE_AMD_VI    2U

typedef struct _IOMMU_HW_UNIT
{
    uint32_t Type;
    uint16_t PciSegment;
    uint16_t Flags;
    uint64_t RegisterBase;
} IOMMU_HW_UNIT;

typedef struct _IOMMU_TOPOLOGY
{
    uint32_t Type;
    uint8_t  HostAddressWidth;
    uint32_t UnitCount;
    IOMMU_HW_UNIT Units[IOMMU_MAX_UNITS];
} IOMMU_TOPOLOGY;

int IommuVerifyAcpiChecksum(const uint8_t *Table, size_t Length);
int IommuParseDmarTable(const uint8_t *Table, size_t Length, IOMMU_TOPOLOGY *Out);
int IommuParseIvrsTable(const uint8_t *Table, size_t Length, IOMMU_TOPOLOGY *Out);

#endif /* _LIBERNT_DRIVERS_IOMMU_H_ */
