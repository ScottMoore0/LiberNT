/*
 * PROJECT:     LiberNT Hardware Abstraction Layer (IOMMU Kernel DMA Protection)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Per-BDF DMA domain isolation, invalid-IOVA fault ring, and IOTLB invalidation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _HAL_IOMMU_DMA_PROTECT_H_
#define _HAL_IOMMU_DMA_PROTECT_H_

#include <stdint.h>
#include <stddef.h>

#define HAL_IOMMU_PAGE_SIZE             0x1000ULL
#define HAL_IOMMU_PAGE_MASK             (HAL_IOMMU_PAGE_SIZE - 1ULL)

#define HAL_IOMMU_PERM_READ             0x01U
#define HAL_IOMMU_PERM_WRITE            0x02U

#define HAL_IOMMU_MAX_DOMAINS           16U
#define HAL_IOMMU_MAX_MAPPINGS          64U
#define HAL_IOMMU_MAX_ATTACHED_BDFS     32U
#define HAL_IOMMU_IOTLB_SIZE            32U
#define HAL_IOMMU_FAULT_RING_SIZE       32U

#define HAL_IOMMU_FAULT_NONE            0U
#define HAL_IOMMU_FAULT_UNATTACHED_BDF  1U
#define HAL_IOMMU_FAULT_UNMAPPED_IOVA   2U
#define HAL_IOMMU_FAULT_PERM_DENIED     3U
#define HAL_IOMMU_FAULT_OUT_OF_APERTURE 4U
#define HAL_IOMMU_FAULT_BAD_PARAM       5U

typedef struct _HAL_IOMMU_BDF
{
    uint16_t Segment;
    uint8_t  Bus;
    uint8_t  Device;
    uint8_t  Function;
} HAL_IOMMU_BDF;

typedef struct _HAL_IOMMU_SG_ELEM
{
    uint64_t PhysAddr;
    uint32_t Length;
} HAL_IOMMU_SG_ELEM;

typedef struct _HAL_IOMMU_MAPPING
{
    uint32_t Active;
    uint32_t Perms;
    uint64_t Iova;
    uint64_t PhysAddr;
} HAL_IOMMU_MAPPING;

typedef struct _HAL_IOMMU_DOMAIN
{
    uint32_t Active;
    uint16_t DomainId;
    uint16_t Segment;
    uint64_t ApertureBase;
    uint64_t ApertureLimit; /* Exclusive */
    uint32_t MappingCount;
    uint32_t AttachedCount;
    uint64_t TlbGeneration;
    HAL_IOMMU_MAPPING Mappings[HAL_IOMMU_MAX_MAPPINGS];
} HAL_IOMMU_DOMAIN;

typedef struct _HAL_IOMMU_BDF_BINDING
{
    uint32_t Active;
    HAL_IOMMU_BDF Bdf;
    uint16_t DomainId;
    uint16_t Reserved;
} HAL_IOMMU_BDF_BINDING;

typedef struct _HAL_IOMMU_IOTLB_ENTRY
{
    uint32_t Valid;
    uint16_t DomainId;
    uint16_t Reserved;
    HAL_IOMMU_BDF Bdf;
    uint64_t IovaPage;
    uint64_t PhysPage;
    uint32_t Perms;
    uint32_t Pad;
    uint64_t Generation;
} HAL_IOMMU_IOTLB_ENTRY;

typedef struct _HAL_IOMMU_FAULT_RECORD
{
    HAL_IOMMU_BDF Bdf;
    uint16_t DomainId;
    uint16_t Reserved;
    uint32_t Reason;
    uint32_t AccessFlags;
    uint64_t Iova;
    uint64_t Sequence;
} HAL_IOMMU_FAULT_RECORD;

typedef struct _HAL_IOMMU_ENGINE
{
    uint32_t Enabled;
    uint32_t DomainCount;
    uint32_t AttachedCount;
    uint32_t FaultHead;
    uint32_t FaultTail;
    uint32_t FaultCount;
    uint32_t FaultDropped;
    uint64_t FaultSequence;
    uint64_t TlbHits;
    uint64_t TlbMisses;
    uint64_t TlbInvalidations;
    HAL_IOMMU_DOMAIN Domains[HAL_IOMMU_MAX_DOMAINS];
    HAL_IOMMU_BDF_BINDING Bindings[HAL_IOMMU_MAX_ATTACHED_BDFS];
    HAL_IOMMU_IOTLB_ENTRY Iotlb[HAL_IOMMU_IOTLB_SIZE];
    HAL_IOMMU_FAULT_RECORD FaultRing[HAL_IOMMU_FAULT_RING_SIZE];
} HAL_IOMMU_ENGINE;

void HalIommuEngineInit(HAL_IOMMU_ENGINE *Engine);

int HalIommuCreateDomain(HAL_IOMMU_ENGINE *Engine,
                         uint16_t DomainId,
                         uint16_t Segment,
                         uint64_t ApertureBase,
                         uint64_t ApertureLength);

int HalIommuAttachBdf(HAL_IOMMU_ENGINE *Engine,
                      const HAL_IOMMU_BDF *Bdf,
                      uint16_t DomainId);

int HalIommuDetachBdf(HAL_IOMMU_ENGINE *Engine,
                      const HAL_IOMMU_BDF *Bdf);

int HalIommuDomainMapPage(HAL_IOMMU_ENGINE *Engine,
                          uint16_t DomainId,
                          uint64_t Iova,
                          uint64_t PhysAddr,
                          uint32_t Perms);

int HalIommuDomainUnmapPage(HAL_IOMMU_ENGINE *Engine,
                            uint16_t DomainId,
                            uint64_t Iova);

int HalIommuMapScatterGather(HAL_IOMMU_ENGINE *Engine,
                             uint16_t DomainId,
                             uint64_t IovaBase,
                             const HAL_IOMMU_SG_ELEM *SgList,
                             size_t SgCount,
                             uint32_t Perms,
                             size_t *MappedPagesOut);

int HalIommuUnmapScatterGather(HAL_IOMMU_ENGINE *Engine,
                               uint16_t DomainId,
                               uint64_t IovaBase,
                               size_t PageCount);

uint32_t HalIommuDmaTranslate(HAL_IOMMU_ENGINE *Engine,
                              const HAL_IOMMU_BDF *Bdf,
                              uint64_t Iova,
                              uint32_t AccessFlags,
                              uint64_t *PhysOut);

int HalIommuPopFault(HAL_IOMMU_ENGINE *Engine,
                     HAL_IOMMU_FAULT_RECORD *FaultOut);


int HalIommuProvisionIsolatedDevice(HAL_IOMMU_ENGINE *Engine,
                                    const HAL_IOMMU_BDF *Bdf,
                                    uint16_t DomainId,
                                    uint64_t ApertureBase,
                                    uint64_t ApertureLength,
                                    uint64_t Iova,
                                    uint64_t PhysAddr,
                                    uint32_t Perms);

#endif /* _HAL_IOMMU_DMA_PROTECT_H_ */
