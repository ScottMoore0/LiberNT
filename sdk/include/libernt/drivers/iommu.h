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


#define IOMMU_MAX_ATTACHED_DEVS     64U

typedef struct _IOMMU_PCI_BDF
{
    uint16_t Segment;
    uint8_t  Bus;
    uint8_t  Device;
    uint8_t  Function;
} IOMMU_PCI_BDF;

typedef struct _IOMMU_SG_ELEMENT
{
    uint64_t PhysAddr;
    uint32_t Length;
} IOMMU_SG_ELEMENT;

typedef struct _IOMMU_DEVICE_ATTACHMENT
{
    uint32_t Active;
    IOMMU_PCI_BDF Bdf;
    IOMMU_DMA_DOMAIN *Domain;
} IOMMU_DEVICE_ATTACHMENT;

typedef struct _IOMMU_DEVICE_TABLE
{
    uint32_t Count;
    IOMMU_DEVICE_ATTACHMENT Entries[IOMMU_MAX_ATTACHED_DEVS];
} IOMMU_DEVICE_TABLE;

void IommuDeviceTableInit(IOMMU_DEVICE_TABLE *Table);
int IommuAttachPciDevice(IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf, IOMMU_DMA_DOMAIN *Domain);
int IommuDetachPciDevice(IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf);
IOMMU_DMA_DOMAIN *IommuLookupPciDomain(const IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf);
int IommuMapScatterGather(IOMMU_DMA_DOMAIN *Domain, uint64_t IovaBase,
                          const IOMMU_SG_ELEMENT *SgList, size_t SgCount,
                          uint32_t Flags, size_t *MappedPagesOut);
int IommuUnmapScatterGather(IOMMU_DMA_DOMAIN *Domain, uint64_t IovaBase, size_t PageCount);

#endif /* _LIBERNT_DRIVERS_IOMMU_H_ */
