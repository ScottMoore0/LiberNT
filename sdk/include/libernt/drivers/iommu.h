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


#define IOMMU_MAP_READ              0x01U
#define IOMMU_MAP_WRITE             0x02U
#define IOMMU_MAX_DOMAIN_MAPPINGS   128U

typedef struct _IOMMU_DMA_MAPPING
{
    uint32_t Active;
    uint32_t Flags;
    uint64_t Iova;
    uint64_t PhysAddr;
} IOMMU_DMA_MAPPING;

typedef struct _IOMMU_DMA_DOMAIN
{
    uint16_t DomainId;
    uint16_t Segment;
    uint32_t MappingCount;
    IOMMU_DMA_MAPPING Mappings[IOMMU_MAX_DOMAIN_MAPPINGS];
} IOMMU_DMA_DOMAIN;

void IommuDomainInit(IOMMU_DMA_DOMAIN *Domain, uint16_t DomainId, uint16_t Segment);
int IommuDomainMapPage(IOMMU_DMA_DOMAIN *Domain, uint64_t Iova, uint64_t PhysAddr, uint32_t Flags);
int IommuDomainUnmapPage(IOMMU_DMA_DOMAIN *Domain, uint64_t Iova);
int IommuDomainTranslateIova(const IOMMU_DMA_DOMAIN *Domain, uint64_t Iova, uint32_t AccessFlags, uint64_t *PhysOut);
const IOMMU_HW_UNIT *IommuFindUnitForSegment(const IOMMU_TOPOLOGY *Topo, uint16_t Segment);

#endif /* _LIBERNT_DRIVERS_IOMMU_H_ */
