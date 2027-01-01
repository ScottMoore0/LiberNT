/*
 * PROJECT:     LiberNT IOMMU HAL DMA Remapping Library
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     PCI BDF-to-domain attachment table & scatter-gather DMA map/unmap engine
 */

#include <string.h>
#include <libernt/drivers/iommu.h>

#define IOMMU_PAGE_SIZE 4096ULL
#define IOMMU_PAGE_MASK (IOMMU_PAGE_SIZE - 1ULL)

static int BdfEqual(const IOMMU_PCI_BDF *A, const IOMMU_PCI_BDF *B)
{
    return (A->Segment == B->Segment &&
            A->Bus == B->Bus &&
            A->Device == B->Device &&
            A->Function == B->Function) ? 1 : 0;
}

void IommuDeviceTableInit(IOMMU_DEVICE_TABLE *Table)
{
    if (!Table)
        return;
    memset(Table, 0, sizeof(*Table));
}

int IommuAttachPciDevice(IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf, IOMMU_DMA_DOMAIN *Domain)
{
    uint32_t i;
    uint32_t FreeSlot = IOMMU_MAX_ATTACHED_DEVS;

    if (!Table || !Bdf || !Domain)
        return 0;
    if (Bdf->Device >= 32U || Bdf->Function >= 8U)
        return 0;
    if (Domain->Segment != Bdf->Segment)
        return 0;

    for (i = 0; i < IOMMU_MAX_ATTACHED_DEVS; ++i)
    {
        if (Table->Entries[i].Active)
        {
            if (BdfEqual(&Table->Entries[i].Bdf, Bdf))
            {
                Table->Entries[i].Domain = Domain;
                return 1;
            }
        }
        else if (FreeSlot == IOMMU_MAX_ATTACHED_DEVS)
        {
            FreeSlot = i;
        }
    }

    if (FreeSlot == IOMMU_MAX_ATTACHED_DEVS)
        return 0;

    Table->Entries[FreeSlot].Active = 1U;
    Table->Entries[FreeSlot].Bdf = *Bdf;
    Table->Entries[FreeSlot].Domain = Domain;
    Table->Count++;
    return 1;
}

int IommuDetachPciDevice(IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf)
{
    uint32_t i;
    if (!Table || !Bdf)
        return 0;
    for (i = 0; i < IOMMU_MAX_ATTACHED_DEVS; ++i)
    {
        if (Table->Entries[i].Active && BdfEqual(&Table->Entries[i].Bdf, Bdf))
        {
            memset(&Table->Entries[i], 0, sizeof(Table->Entries[i]));
            if (Table->Count > 0U)
                Table->Count--;
            return 1;
        }
    }
    return 0;
}

IOMMU_DMA_DOMAIN *IommuLookupPciDomain(const IOMMU_DEVICE_TABLE *Table, const IOMMU_PCI_BDF *Bdf)
{
    uint32_t i;
    if (!Table || !Bdf)
        return NULL;
    for (i = 0; i < IOMMU_MAX_ATTACHED_DEVS; ++i)
    {
        if (Table->Entries[i].Active && BdfEqual(&Table->Entries[i].Bdf, Bdf))
            return Table->Entries[i].Domain;
    }
    return NULL;
}

int IommuMapScatterGather(IOMMU_DMA_DOMAIN *Domain, uint64_t IovaBase,
                          const IOMMU_SG_ELEMENT *SgList, size_t SgCount,
                          uint32_t Flags, size_t *MappedPagesOut)
{
    size_t i, Mapped = 0;
    uint64_t CurIova = IovaBase;

    if (!Domain || !SgList || SgCount == 0U || (IovaBase & IOMMU_PAGE_MASK) != 0ULL)
        return 0;

    for (i = 0; i < SgCount; ++i)
    {
        uint64_t Pa = SgList[i].PhysAddr;
        uint32_t Len = SgList[i].Length;
        uint32_t Pages, p;

        if (Len == 0U || (Pa & IOMMU_PAGE_MASK) != 0ULL || (Len & (uint32_t)IOMMU_PAGE_MASK) != 0U)
        {
            IommuUnmapScatterGather(Domain, IovaBase, Mapped);
            return 0;
        }
        Pages = Len / (uint32_t)IOMMU_PAGE_SIZE;
        for (p = 0; p < Pages; ++p)
        {
            if (!IommuDomainMapPage(Domain, CurIova, Pa + ((uint64_t)p * IOMMU_PAGE_SIZE), Flags))
            {
                IommuUnmapScatterGather(Domain, IovaBase, Mapped);
                return 0;
            }
            CurIova += IOMMU_PAGE_SIZE;
            Mapped++;
        }
    }

    if (MappedPagesOut)
        *MappedPagesOut = Mapped;
    return 1;
}

int IommuUnmapScatterGather(IOMMU_DMA_DOMAIN *Domain, uint64_t IovaBase, size_t PageCount)
{
    size_t i;
    int Unmapped = 0;
    if (!Domain || (IovaBase & IOMMU_PAGE_MASK) != 0ULL)
        return 0;
    for (i = 0; i < PageCount; ++i)
    {
        if (IommuDomainUnmapPage(Domain, IovaBase + ((uint64_t)i * IOMMU_PAGE_SIZE)))
            Unmapped++;
    }
    return (Unmapped == (int)PageCount) ? 1 : 0;
}
