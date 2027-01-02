/*
 * PROJECT:     LiberNT Hardware Abstraction Layer (IOMMU Kernel DMA Protection)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Per-BDF DMA domain isolation, invalid-IOVA fault ring, and IOTLB invalidation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "dma_protect.h"

static int BdfValid(const HAL_IOMMU_BDF *Bdf)
{
    if (!Bdf)
        return 0;
    return (Bdf->Device < 32U) && (Bdf->Function < 8U);
}

static int BdfEqual(const HAL_IOMMU_BDF *A, const HAL_IOMMU_BDF *B)
{
    return (A->Segment == B->Segment) &&
           (A->Bus == B->Bus) &&
           (A->Device == B->Device) &&
           (A->Function == B->Function);
}

static HAL_IOMMU_DOMAIN *FindDomain(HAL_IOMMU_ENGINE *Engine, uint16_t DomainId)
{
    uint32_t i;
    if (!Engine || DomainId == 0U)
        return NULL;
    for (i = 0; i < HAL_IOMMU_MAX_DOMAINS; ++i)
    {
        if (Engine->Domains[i].Active && Engine->Domains[i].DomainId == DomainId)
            return &Engine->Domains[i];
    }
    return NULL;
}

static HAL_IOMMU_BDF_BINDING *FindBinding(HAL_IOMMU_ENGINE *Engine, const HAL_IOMMU_BDF *Bdf)
{
    uint32_t i;
    for (i = 0; i < HAL_IOMMU_MAX_ATTACHED_BDFS; ++i)
    {
        if (Engine->Bindings[i].Active && BdfEqual(&Engine->Bindings[i].Bdf, Bdf))
            return &Engine->Bindings[i];
    }
    return NULL;
}

static uint32_t IotlbIndex(const HAL_IOMMU_BDF *Bdf, uint64_t IovaPage)
{
    uint64_t Mix = ((uint64_t)Bdf->Segment << 24) ^
                   ((uint64_t)Bdf->Bus << 16) ^
                   ((uint64_t)Bdf->Device << 8) ^
                   (uint64_t)Bdf->Function ^
                   (IovaPage >> 12);
    return (uint32_t)(Mix % HAL_IOMMU_IOTLB_SIZE);
}

static void InvalidateIotlbForBdf(HAL_IOMMU_ENGINE *Engine, const HAL_IOMMU_BDF *Bdf)
{
    uint32_t i;
    for (i = 0; i < HAL_IOMMU_IOTLB_SIZE; ++i)
    {
        if (Engine->Iotlb[i].Valid && BdfEqual(&Engine->Iotlb[i].Bdf, Bdf))
        {
            memset(&Engine->Iotlb[i], 0, sizeof(Engine->Iotlb[i]));
        }
    }
    Engine->TlbInvalidations++;
}

static void InvalidateIotlbForDomainPage(HAL_IOMMU_ENGINE *Engine, uint16_t DomainId, uint64_t IovaPage)
{
    uint32_t i;
    for (i = 0; i < HAL_IOMMU_IOTLB_SIZE; ++i)
    {
        if (Engine->Iotlb[i].Valid &&
            Engine->Iotlb[i].DomainId == DomainId &&
            Engine->Iotlb[i].IovaPage == IovaPage)
        {
            memset(&Engine->Iotlb[i], 0, sizeof(Engine->Iotlb[i]));
        }
    }
    Engine->TlbInvalidations++;
}

static void PushFault(HAL_IOMMU_ENGINE *Engine,
                      const HAL_IOMMU_BDF *Bdf,
                      uint16_t DomainId,
                      uint64_t Iova,
                      uint32_t AccessFlags,
                      uint32_t Reason)
{
    HAL_IOMMU_FAULT_RECORD *Rec;

    if (!Engine)
        return;

    Engine->FaultSequence++;
    if (Engine->FaultCount >= HAL_IOMMU_FAULT_RING_SIZE)
    {
        Engine->FaultDropped++;
        return;
    }

    Rec = &Engine->FaultRing[Engine->FaultTail];
    memset(Rec, 0, sizeof(*Rec));
    if (Bdf)
        Rec->Bdf = *Bdf;
    Rec->DomainId = DomainId;
    Rec->Reason = Reason;
    Rec->AccessFlags = AccessFlags;
    Rec->Iova = Iova;
    Rec->Sequence = Engine->FaultSequence;

    Engine->FaultTail = (Engine->FaultTail + 1U) % HAL_IOMMU_FAULT_RING_SIZE;
    Engine->FaultCount++;
}

void HalIommuEngineInit(HAL_IOMMU_ENGINE *Engine)
{
    if (!Engine)
        return;
    memset(Engine, 0, sizeof(*Engine));
    Engine->Enabled = 1U;
}

int HalIommuCreateDomain(HAL_IOMMU_ENGINE *Engine,
                         uint16_t DomainId,
                         uint16_t Segment,
                         uint64_t ApertureBase,
                         uint64_t ApertureLength)
{
    uint32_t i;
    int FreeIdx = -1;

    if (!Engine || !Engine->Enabled || DomainId == 0U)
        return 0;
    if (ApertureLength == 0ULL ||
        (ApertureBase & HAL_IOMMU_PAGE_MASK) != 0ULL ||
        (ApertureLength & HAL_IOMMU_PAGE_MASK) != 0ULL ||
        ApertureBase + ApertureLength < ApertureBase)
    {
        return 0;
    }

    for (i = 0; i < HAL_IOMMU_MAX_DOMAINS; ++i)
    {
        if (Engine->Domains[i].Active && Engine->Domains[i].DomainId == DomainId)
            return 0;
        if (!Engine->Domains[i].Active && FreeIdx < 0)
            FreeIdx = (int)i;
    }
    if (FreeIdx < 0)
        return 0;

    memset(&Engine->Domains[FreeIdx], 0, sizeof(Engine->Domains[FreeIdx]));
    Engine->Domains[FreeIdx].Active = 1U;
    Engine->Domains[FreeIdx].DomainId = DomainId;
    Engine->Domains[FreeIdx].Segment = Segment;
    Engine->Domains[FreeIdx].ApertureBase = ApertureBase;
    Engine->Domains[FreeIdx].ApertureLimit = ApertureBase + ApertureLength;
    Engine->Domains[FreeIdx].TlbGeneration = 1ULL;
    Engine->DomainCount++;
    return 1;
}

int HalIommuAttachBdf(HAL_IOMMU_ENGINE *Engine,
                      const HAL_IOMMU_BDF *Bdf,
                      uint16_t DomainId)
{
    HAL_IOMMU_DOMAIN *Dom;
    uint32_t i;
    int FreeIdx = -1;

    if (!Engine || !Engine->Enabled || !BdfValid(Bdf))
        return 0;

    Dom = FindDomain(Engine, DomainId);
    if (!Dom || Dom->Segment != Bdf->Segment)
        return 0;

    /* Strict per-BDF isolation: a domain cannot be shared by two different BDFs */
    if (Dom->AttachedCount > 0U)
        return 0;

    if (FindBinding(Engine, Bdf) != NULL)
        return 0;

    for (i = 0; i < HAL_IOMMU_MAX_ATTACHED_BDFS; ++i)
    {
        if (!Engine->Bindings[i].Active)
        {
            FreeIdx = (int)i;
            break;
        }
    }
    if (FreeIdx < 0)
        return 0;

    Engine->Bindings[FreeIdx].Active = 1U;
    Engine->Bindings[FreeIdx].Bdf = *Bdf;
    Engine->Bindings[FreeIdx].DomainId = DomainId;
    Dom->AttachedCount = 1U;
    Engine->AttachedCount++;
    InvalidateIotlbForBdf(Engine, Bdf);
    return 1;
}

int HalIommuDetachBdf(HAL_IOMMU_ENGINE *Engine,
                      const HAL_IOMMU_BDF *Bdf)
{
    HAL_IOMMU_BDF_BINDING *Bind;
    HAL_IOMMU_DOMAIN *Dom;

    if (!Engine || !Engine->Enabled || !BdfValid(Bdf))
        return 0;

    Bind = FindBinding(Engine, Bdf);
    if (!Bind)
        return 0;

    Dom = FindDomain(Engine, Bind->DomainId);
    if (Dom)
    {
        if (Dom->AttachedCount > 0U)
            Dom->AttachedCount--;
        Dom->TlbGeneration++;
    }

    /* Immediately flush IOTLB entries for detached BDF so stale DMA fails closed */
    InvalidateIotlbForBdf(Engine, Bdf);
    memset(Bind, 0, sizeof(*Bind));
    if (Engine->AttachedCount > 0U)
        Engine->AttachedCount--;
    return 1;
}

int HalIommuDomainMapPage(HAL_IOMMU_ENGINE *Engine,
                          uint16_t DomainId,
                          uint64_t Iova,
                          uint64_t PhysAddr,
                          uint32_t Perms)
{
    HAL_IOMMU_DOMAIN *Dom;
    uint32_t i;
    int FreeIdx = -1;

    if (!Engine || !Engine->Enabled)
        return 0;
    if ((Iova & HAL_IOMMU_PAGE_MASK) != 0ULL || (PhysAddr & HAL_IOMMU_PAGE_MASK) != 0ULL)
        return 0;
    if ((Perms & (HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE)) == 0U ||
        (Perms & ~(HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE)) != 0U)
    {
        return 0;
    }

    Dom = FindDomain(Engine, DomainId);
    if (!Dom)
        return 0;
    if (Iova < Dom->ApertureBase || Iova >= Dom->ApertureLimit)
        return 0;

    for (i = 0; i < HAL_IOMMU_MAX_MAPPINGS; ++i)
    {
        if (Dom->Mappings[i].Active && Dom->Mappings[i].Iova == Iova)
        {
            Dom->Mappings[i].PhysAddr = PhysAddr;
            Dom->Mappings[i].Perms = Perms;
            Dom->TlbGeneration++;
            InvalidateIotlbForDomainPage(Engine, DomainId, Iova);
            return 1;
        }
        if (!Dom->Mappings[i].Active && FreeIdx < 0)
            FreeIdx = (int)i;
    }
    if (FreeIdx < 0)
        return 0;

    Dom->Mappings[FreeIdx].Active = 1U;
    Dom->Mappings[FreeIdx].Iova = Iova;
    Dom->Mappings[FreeIdx].PhysAddr = PhysAddr;
    Dom->Mappings[FreeIdx].Perms = Perms;
    Dom->MappingCount++;
    Dom->TlbGeneration++;
    InvalidateIotlbForDomainPage(Engine, DomainId, Iova);
    return 1;
}

int HalIommuDomainUnmapPage(HAL_IOMMU_ENGINE *Engine,
                            uint16_t DomainId,
                            uint64_t Iova)
{
    HAL_IOMMU_DOMAIN *Dom;
    uint32_t i;

    if (!Engine || !Engine->Enabled || (Iova & HAL_IOMMU_PAGE_MASK) != 0ULL)
        return 0;

    Dom = FindDomain(Engine, DomainId);
    if (!Dom)
        return 0;

    for (i = 0; i < HAL_IOMMU_MAX_MAPPINGS; ++i)
    {
        if (Dom->Mappings[i].Active && Dom->Mappings[i].Iova == Iova)
        {
            memset(&Dom->Mappings[i], 0, sizeof(Dom->Mappings[i]));
            if (Dom->MappingCount > 0U)
                Dom->MappingCount--;
            Dom->TlbGeneration++;
            InvalidateIotlbForDomainPage(Engine, DomainId, Iova);
            return 1;
        }
    }
    return 0;
}

int HalIommuMapScatterGather(HAL_IOMMU_ENGINE *Engine,
                             uint16_t DomainId,
                             uint64_t IovaBase,
                             const HAL_IOMMU_SG_ELEM *SgList,
                             size_t SgCount,
                             uint32_t Perms,
                             size_t *MappedPagesOut)
{
    size_t i, Mapped = 0;
    uint64_t CurIova = IovaBase;

    if (MappedPagesOut)
        *MappedPagesOut = 0;
    if (!Engine || !SgList || SgCount == 0U || (IovaBase & HAL_IOMMU_PAGE_MASK) != 0ULL)
        return 0;

    for (i = 0; i < SgCount; ++i)
    {
        uint64_t Pa = SgList[i].PhysAddr;
        uint32_t Len = SgList[i].Length;
        uint32_t Pages, p;

        if (Len == 0U || (Pa & HAL_IOMMU_PAGE_MASK) != 0ULL || (Len & (uint32_t)HAL_IOMMU_PAGE_MASK) != 0U)
        {
            (void)HalIommuUnmapScatterGather(Engine, DomainId, IovaBase, Mapped);
            return 0;
        }
        Pages = Len / (uint32_t)HAL_IOMMU_PAGE_SIZE;
        for (p = 0; p < Pages; ++p)
        {
            if (CurIova + HAL_IOMMU_PAGE_SIZE < CurIova ||
                !HalIommuDomainMapPage(Engine, DomainId, CurIova, Pa + ((uint64_t)p * HAL_IOMMU_PAGE_SIZE), Perms))
            {
                (void)HalIommuUnmapScatterGather(Engine, DomainId, IovaBase, Mapped);
                return 0;
            }
            CurIova += HAL_IOMMU_PAGE_SIZE;
            Mapped++;
        }
    }

    if (MappedPagesOut)
        *MappedPagesOut = Mapped;
    return 1;
}

int HalIommuUnmapScatterGather(HAL_IOMMU_ENGINE *Engine,
                               uint16_t DomainId,
                               uint64_t IovaBase,
                               size_t PageCount)
{
    size_t i, Unmapped = 0;
    if (!Engine || (IovaBase & HAL_IOMMU_PAGE_MASK) != 0ULL)
        return 0;
    for (i = 0; i < PageCount; ++i)
    {
        if (HalIommuDomainUnmapPage(Engine, DomainId, IovaBase + ((uint64_t)i * HAL_IOMMU_PAGE_SIZE)))
            Unmapped++;
    }
    return (Unmapped == PageCount) ? 1 : 0;
}

uint32_t HalIommuDmaTranslate(HAL_IOMMU_ENGINE *Engine,
                              const HAL_IOMMU_BDF *Bdf,
                              uint64_t Iova,
                              uint32_t AccessFlags,
                              uint64_t *PhysOut)
{
    HAL_IOMMU_BDF_BINDING *Bind;
    HAL_IOMMU_DOMAIN *Dom;
    uint64_t PageIova;
    uint64_t Offset;
    uint32_t TlbIdx;
    HAL_IOMMU_IOTLB_ENTRY *Tlb;
    uint32_t i;

    if (PhysOut)
        *PhysOut = 0ULL;
    if (!Engine || !Engine->Enabled || !BdfValid(Bdf))
        return HAL_IOMMU_FAULT_BAD_PARAM;
    if ((AccessFlags & (HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE)) == 0U ||
        (AccessFlags & ~(HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE)) != 0U)
    {
        PushFault(Engine, Bdf, 0U, Iova, AccessFlags, HAL_IOMMU_FAULT_BAD_PARAM);
        return HAL_IOMMU_FAULT_BAD_PARAM;
    }

    Bind = FindBinding(Engine, Bdf);
    if (!Bind)
    {
        PushFault(Engine, Bdf, 0U, Iova, AccessFlags, HAL_IOMMU_FAULT_UNATTACHED_BDF);
        return HAL_IOMMU_FAULT_UNATTACHED_BDF;
    }

    Dom = FindDomain(Engine, Bind->DomainId);
    if (!Dom)
    {
        PushFault(Engine, Bdf, Bind->DomainId, Iova, AccessFlags, HAL_IOMMU_FAULT_UNATTACHED_BDF);
        return HAL_IOMMU_FAULT_UNATTACHED_BDF;
    }

    PageIova = Iova & ~HAL_IOMMU_PAGE_MASK;
    Offset = Iova & HAL_IOMMU_PAGE_MASK;

    if (PageIova < Dom->ApertureBase || PageIova >= Dom->ApertureLimit)
    {
        PushFault(Engine, Bdf, Dom->DomainId, Iova, AccessFlags, HAL_IOMMU_FAULT_OUT_OF_APERTURE);
        return HAL_IOMMU_FAULT_OUT_OF_APERTURE;
    }

    TlbIdx = IotlbIndex(Bdf, PageIova);
    Tlb = &Engine->Iotlb[TlbIdx];
    if (Tlb->Valid &&
        Tlb->DomainId == Dom->DomainId &&
        Tlb->Generation == Dom->TlbGeneration &&
        BdfEqual(&Tlb->Bdf, Bdf) &&
        Tlb->IovaPage == PageIova)
    {
        Engine->TlbHits++;
        if ((Tlb->Perms & AccessFlags) != AccessFlags)
        {
            PushFault(Engine, Bdf, Dom->DomainId, Iova, AccessFlags, HAL_IOMMU_FAULT_PERM_DENIED);
            return HAL_IOMMU_FAULT_PERM_DENIED;
        }
        if (PhysOut)
            *PhysOut = Tlb->PhysPage + Offset;
        return HAL_IOMMU_FAULT_NONE;
    }

    Engine->TlbMisses++;
    for (i = 0; i < HAL_IOMMU_MAX_MAPPINGS; ++i)
    {
        if (Dom->Mappings[i].Active && Dom->Mappings[i].Iova == PageIova)
        {
            if ((Dom->Mappings[i].Perms & AccessFlags) != AccessFlags)
            {
                PushFault(Engine, Bdf, Dom->DomainId, Iova, AccessFlags, HAL_IOMMU_FAULT_PERM_DENIED);
                return HAL_IOMMU_FAULT_PERM_DENIED;
            }
            Tlb->Valid = 1U;
            Tlb->DomainId = Dom->DomainId;
            Tlb->Bdf = *Bdf;
            Tlb->IovaPage = PageIova;
            Tlb->PhysPage = Dom->Mappings[i].PhysAddr;
            Tlb->Perms = Dom->Mappings[i].Perms;
            Tlb->Generation = Dom->TlbGeneration;
            if (PhysOut)
                *PhysOut = Dom->Mappings[i].PhysAddr + Offset;
            return HAL_IOMMU_FAULT_NONE;
        }
    }

    PushFault(Engine, Bdf, Dom->DomainId, Iova, AccessFlags, HAL_IOMMU_FAULT_UNMAPPED_IOVA);
    return HAL_IOMMU_FAULT_UNMAPPED_IOVA;
}

int HalIommuPopFault(HAL_IOMMU_ENGINE *Engine,
                     HAL_IOMMU_FAULT_RECORD *FaultOut)
{
    if (!Engine || !FaultOut || Engine->FaultCount == 0U)
        return 0;

    *FaultOut = Engine->FaultRing[Engine->FaultHead];
    Engine->FaultHead = (Engine->FaultHead + 1U) % HAL_IOMMU_FAULT_RING_SIZE;
    Engine->FaultCount--;
    return 1;
}

int HalIommuProvisionIsolatedDevice(HAL_IOMMU_ENGINE *Engine,
                                    const HAL_IOMMU_BDF *Bdf,
                                    uint16_t DomainId,
                                    uint64_t ApertureBase,
                                    uint64_t ApertureLength,
                                    uint64_t Iova,
                                    uint64_t PhysAddr,
                                    uint32_t Perms)
{
    uint64_t Translated = 0ULL;

    if (!Engine || !Bdf || DomainId == 0U || (Perms & (HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE)) == 0U)
        return 0;
    if (!HalIommuCreateDomain(Engine, DomainId, Bdf->Segment, ApertureBase, ApertureLength))
        return 0;
    if (!HalIommuAttachBdf(Engine, Bdf, DomainId))
        return 0;
    if (!HalIommuDomainMapPage(Engine, DomainId, Iova, PhysAddr, Perms))
        return 0;
    if (HalIommuDmaTranslate(Engine, Bdf, Iova, Perms, &Translated) != HAL_IOMMU_FAULT_NONE)
        return 0;
    return (Translated == PhysAddr) ? 1 : 0;
}
