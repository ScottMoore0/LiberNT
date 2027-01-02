/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Kernel DMA Protection: per-BDF isolation, invalid-IOVA faults, and detach IOTLB flush
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "hal/halx86/iommu/dma_protect.c"

int main(void)
{
    HAL_IOMMU_ENGINE Eng;
    HAL_IOMMU_BDF DevA = { 0U, 1U, 2U, 0U };
    HAL_IOMMU_BDF DevB = { 0U, 1U, 3U, 0U };
    HAL_IOMMU_BDF BadDev = { 0U, 0U, 32U, 0U };
    HAL_IOMMU_FAULT_RECORD Fault;
    uint64_t Phys = 0;

    HalIommuEngineInit(&Eng);

    /* 1. Create two isolated DMA domains on Segment 0 */
    HOST_CHECK(HalIommuCreateDomain(&Eng, 0U, 0U, 0x100000ULL, 0x100000ULL) == 0);
    HOST_CHECK(HalIommuCreateDomain(&Eng, 1U, 0U, 0x100001ULL, 0x100000ULL) == 0);
    HOST_CHECK(HalIommuCreateDomain(&Eng, 1U, 0U, 0x100000ULL, 0x100000ULL) == 1);
    HOST_CHECK(HalIommuCreateDomain(&Eng, 1U, 0U, 0x200000ULL, 0x100000ULL) == 0);
    HOST_CHECK(HalIommuCreateDomain(&Eng, 2U, 0U, 0x100000ULL, 0x100000ULL) == 1);

    /* Negative: unattached BDF DMA must fault and log UNATTACHED_BDF */
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNATTACHED_BDF);
    HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1);
    HOST_CHECK(Fault.Reason == HAL_IOMMU_FAULT_UNATTACHED_BDF && Fault.Bdf.Device == 2U && Fault.Iova == 0x100000ULL);
    HOST_CHECK(HalIommuAttachBdf(&Eng, &BadDev, 1U) == 0);

    /* 2. Attach DevA -> Domain 1, enforce strict 1-BDF-per-domain (DevB cannot share Domain 1) */
    HOST_CHECK(HalIommuAttachBdf(&Eng, &DevA, 1U) == 1);
    HOST_CHECK(HalIommuAttachBdf(&Eng, &DevB, 1U) == 0);
    HOST_CHECK(HalIommuAttachBdf(&Eng, &DevB, 2U) == 1);

    /* 3. Map DevA IOVA 0x100000 -> HPA 0x50000000 (READ ONLY), DevB IOVA 0x101000 -> HPA 0x60000000 (RW) */
    HOST_CHECK(HalIommuDomainMapPage(&Eng, 1U, 0x100000ULL, 0x50000000ULL, HAL_IOMMU_PERM_READ) == 1);
    HOST_CHECK(HalIommuDomainMapPage(&Eng, 2U, 0x101000ULL, 0x60000000ULL, HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE) == 1);

    /* Positive DevA read (populates IOTLB, second access hits IOTLB) */
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100234ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_NONE);
    HOST_CHECK(Phys == 0x50000234ULL);
    HOST_CHECK(Eng.TlbMisses == 1ULL && Eng.TlbHits == 0ULL);
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100555ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_NONE);
    HOST_CHECK(Phys == 0x50000555ULL);
    HOST_CHECK(Eng.TlbHits == 1ULL);

    /* Negative: DevA write to READ-ONLY page faults PERM_DENIED (even on IOTLB hit!) */
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100000ULL, HAL_IOMMU_PERM_WRITE, &Phys) == HAL_IOMMU_FAULT_PERM_DENIED);
    HOST_CHECK(Phys == 0ULL);
    HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1 && Fault.Reason == HAL_IOMMU_FAULT_PERM_DENIED);

    /* Negative: Strict cross-BDF isolation (DevB cannot access DevA's IOVA 0x100000, DevA cannot access DevB's 0x101000) */
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevB, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNMAPPED_IOVA);
    HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1 && Fault.Reason == HAL_IOMMU_FAULT_UNMAPPED_IOVA && Fault.DomainId == 2U);
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x101000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNMAPPED_IOVA);
    HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1 && Fault.Reason == HAL_IOMMU_FAULT_UNMAPPED_IOVA && Fault.DomainId == 1U);

    /* Boundary: exact ApertureLimit (0x200000) is out-of-aperture */
    HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x200000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_OUT_OF_APERTURE);
    HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1 && Fault.Reason == HAL_IOMMU_FAULT_OUT_OF_APERTURE);

    /* 4. Device-detach IOTLB invalidation: cached DevA IOVA 0x100000 must immediately fault after detach */
    {
        uint64_t InvBefore = Eng.TlbInvalidations;
        HOST_CHECK(HalIommuDetachBdf(&Eng, &DevA) == 1);
        HOST_CHECK(Eng.TlbInvalidations > InvBefore);
        HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNATTACHED_BDF);
        HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1 && Fault.Reason == HAL_IOMMU_FAULT_UNATTACHED_BDF);
        /* Re-attaching DevA works, then unmapping page invalidates IOTLB immediately */
        HOST_CHECK(HalIommuAttachBdf(&Eng, &DevA, 1U) == 1);
        HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_NONE);
        HOST_CHECK(HalIommuDomainUnmapPage(&Eng, 1U, 0x100000ULL) == 1);
        HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNMAPPED_IOVA);
        HOST_CHECK(HalIommuPopFault(&Eng, &Fault) == 1);
    }

    /* 5. Atomic scatter-gather map & setup-failure cleanup rollback */
    {
        HAL_IOMMU_SG_ELEM GoodSg[2] = { { 0x70000000ULL, 0x2000U }, { 0x71000000ULL, 0x1000U } };
        HAL_IOMMU_SG_ELEM BadSg[2]  = { { 0x72000000ULL, 0x2000U }, { 0x73000100ULL, 0x1000U } };
        size_t Mapped = 0;

        HOST_CHECK(HalIommuMapScatterGather(&Eng, 1U, 0x110000ULL, GoodSg, 2U, HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE, &Mapped) == 1);
        HOST_CHECK(Mapped == 3U);
        HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x112000ULL, HAL_IOMMU_PERM_WRITE, &Phys) == HAL_IOMMU_FAULT_NONE && Phys == 0x71000000ULL);

        /* BadSg fails on second element; first 2 pages must be rolled back completely */
        HOST_CHECK(HalIommuMapScatterGather(&Eng, 1U, 0x120000ULL, BadSg, 2U, HAL_IOMMU_PERM_READ, &Mapped) == 0);
        HOST_CHECK(Mapped == 0U);
        HOST_CHECK(HalIommuDmaTranslate(&Eng, &DevA, 0x120000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNMAPPED_IOVA);
        HOST_CHECK(HalIommuUnmapScatterGather(&Eng, 1U, 0x110000ULL, 3U) == 1);
    }

    /* 6. Fault ring overflow tracking */
    {
        uint32_t k;
        while (HalIommuPopFault(&Eng, &Fault)) {}
        for (k = 0; k < HAL_IOMMU_FAULT_RING_SIZE + 3U; ++k)
            (void)HalIommuDmaTranslate(&Eng, &DevA, 0x150000ULL + ((uint64_t)k * 0x1000ULL), HAL_IOMMU_PERM_READ, &Phys);
        HOST_CHECK(Eng.FaultCount == HAL_IOMMU_FAULT_RING_SIZE);
        HOST_CHECK(Eng.FaultDropped == 3U);
    }

    {
        HAL_IOMMU_ENGINE Iso;
        HAL_IOMMU_BDF Dev1 = { 0U, 0U, 1U, 0U };
        HAL_IOMMU_BDF Dev2 = { 0U, 0U, 2U, 0U };
        HAL_IOMMU_BDF Dev3 = { 0U, 0U, 3U, 0U };
        HAL_IOMMU_FAULT_RECORD IsoFault;
        uint64_t Phys = 0ULL;

        HalIommuEngineInit(&Iso);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(NULL, &Dev1, 1U, 0x100000ULL, 0x1000000ULL, 0x100000ULL, 0x100000ULL, HAL_IOMMU_PERM_READ) == 0);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev1, 0U, 0x100000ULL, 0x1000000ULL, 0x100000ULL, 0x100000ULL, HAL_IOMMU_PERM_READ) == 0);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev1, 1U, 0x100000ULL, 0x1000000ULL, 0x100000ULL, 0x100000ULL, 0U) == 0);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev1, 1U, 0x100000ULL, 0x1000000ULL, 0x100000ULL, 0x100000ULL,
                                                   HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE) == 1);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev2, 2U, 0x100000ULL, 0x1000000ULL, 0x101000ULL, 0x101000ULL,
                                                   HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE) == 1);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev3, 1U, 0x100000ULL, 0x1000000ULL, 0x102000ULL, 0x102000ULL,
                                                   HAL_IOMMU_PERM_READ) == 0);
        HOST_CHECK(HalIommuCreateDomain(&Iso, 9U, 0U, 0x100000ULL, 0x1000000ULL) == 1);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev3, 9U, 0x100000ULL, 0x1000000ULL, 0x103000ULL, 0x103000ULL,
                                                   HAL_IOMMU_PERM_READ) == 0);
        HOST_CHECK(HalIommuProvisionIsolatedDevice(&Iso, &Dev1, 10U, 0x100000ULL, 0x1000000ULL, 0x100000ULL, 0x100000ULL,
                                                   HAL_IOMMU_PERM_READ) == 0);
        HOST_CHECK(HalIommuDmaTranslate(&Iso, &Dev2, 0x100000ULL, HAL_IOMMU_PERM_READ, &Phys) == HAL_IOMMU_FAULT_UNMAPPED_IOVA);
        HOST_CHECK(HalIommuPopFault(&Iso, &IsoFault) == 1 && IsoFault.Reason == HAL_IOMMU_FAULT_UNMAPPED_IOVA && IsoFault.DomainId == 2U);
    }

    return HOST_CHECK_DONE();
}
