/*
 * PROJECT:     LiberNT ACPI & Hardware IOMMU Library
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     DMA remapping domain IOVA -> HPA mapping, permission enforcement, and unit binding
 */

#include <string.h>
#include <libernt/drivers/iommu.h>

void IommuDomainInit(IOMMU_DMA_DOMAIN *Domain, uint16_t DomainId, uint16_t Segment)
{
    if (!Domain)
        return;
    memset(Domain, 0, sizeof(*Domain));
    Domain->DomainId = DomainId;
    Domain->Segment = Segment;
}

int IommuDomainMapPage(IOMMU_DMA_DOMAIN *Domain, uint64_t Iova, uint64_t PhysAddr, uint32_t Flags)
{
    uint32_t i;
    int FreeIdx = -1;

    if (!Domain || (Iova & 0xFFFULL) != 0 || (PhysAddr & 0xFFFULL) != 0)
        return 0;
    if ((Flags & (IOMMU_MAP_READ | IOMMU_MAP_WRITE)) == 0U)
        return 0;

    for (i = 0; i < IOMMU_MAX_DOMAIN_MAPPINGS; ++i)
    {
        if (Domain->Mappings[i].Active && Domain->Mappings[i].Iova == Iova)
        {
            Domain->Mappings[i].PhysAddr = PhysAddr;
            Domain->Mappings[i].Flags = Flags;
            return 1;
        }
        if (!Domain->Mappings[i].Active && FreeIdx < 0)
            FreeIdx = (int)i;
    }
    if (FreeIdx < 0)
        return 0;

    Domain->Mappings[FreeIdx].Active = 1U;
    Domain->Mappings[FreeIdx].Iova = Iova;
    Domain->Mappings[FreeIdx].PhysAddr = PhysAddr;
    Domain->Mappings[FreeIdx].Flags = Flags;
    Domain->MappingCount++;
    return 1;
}

int IommuDomainUnmapPage(IOMMU_DMA_DOMAIN *Domain, uint64_t Iova)
{
    uint32_t i;

    if (!Domain || (Iova & 0xFFFULL) != 0)
        return 0;

    for (i = 0; i < IOMMU_MAX_DOMAIN_MAPPINGS; ++i)
    {
        if (Domain->Mappings[i].Active && Domain->Mappings[i].Iova == Iova)
        {
            Domain->Mappings[i].Active = 0U;
            Domain->Mappings[i].Iova = 0;
            Domain->Mappings[i].PhysAddr = 0;
            Domain->Mappings[i].Flags = 0;
            if (Domain->MappingCount > 0U)
                Domain->MappingCount--;
            return 1;
        }
    }
    return 0;
}

int IommuDomainTranslateIova(const IOMMU_DMA_DOMAIN *Domain, uint64_t Iova, uint32_t AccessFlags, uint64_t *PhysOut)
{
    uint64_t PageBase = Iova & ~0xFFFULL;
    uint64_t Offset = Iova & 0xFFFULL;
    uint32_t i;

    if (!Domain || !PhysOut || AccessFlags == 0U)
        return 0;

    for (i = 0; i < IOMMU_MAX_DOMAIN_MAPPINGS; ++i)
    {
        if (Domain->Mappings[i].Active && Domain->Mappings[i].Iova == PageBase)
        {
            if ((Domain->Mappings[i].Flags & AccessFlags) != AccessFlags)
                return 0;
            *PhysOut = Domain->Mappings[i].PhysAddr | Offset;
            return 1;
        }
    }
    return 0;
}

const IOMMU_HW_UNIT *IommuFindUnitForSegment(const IOMMU_TOPOLOGY *Topo, uint16_t Segment)
{
    uint32_t i;
    if (!Topo)
        return NULL;
    for (i = 0; i < Topo->UnitCount; ++i)
    {
        if (Topo->Units[i].PciSegment == Segment)
            return &Topo->Units[i];
    }
    return NULL;
}
