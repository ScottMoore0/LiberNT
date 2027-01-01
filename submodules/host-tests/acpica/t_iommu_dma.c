/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     IOMMU PCI BDF-to-domain attachment & scatter-gather DMA map/unmap tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../sdk/lib/drivers/iommu/iommu_domain.c"
#include "../../sdk/lib/drivers/iommu/iommu_dma.c"

int main(void)
{
    IOMMU_DMA_DOMAIN Dom;
    IOMMU_DEVICE_TABLE Tbl;
    IOMMU_PCI_BDF NvmeBdf = { 0, 2, 0, 0 };
    IOMMU_PCI_BDF BadSegBdf = { 1, 2, 0, 0 };
    IOMMU_SG_ELEMENT Sg[2] = {
        { 0x1000000ULL, 8192U },
        { 0x2000000ULL, 4096U }
    };
    IOMMU_SG_ELEMENT BadSg[2] = {
        { 0x3000000ULL, 4096U },
        { 0x3001001ULL, 4096U } /* unaligned -> triggers rollback */
    };
    size_t Pages = 0;
    uint64_t Phys = 0;

    IommuDomainInit(&Dom, 7, 0);
    IommuDeviceTableInit(&Tbl);

    HOST_CHECK(IommuAttachPciDevice(&Tbl, &BadSegBdf, &Dom) == 0);
    HOST_CHECK(IommuAttachPciDevice(&Tbl, &NvmeBdf, &Dom) == 1);
    HOST_CHECK(IommuLookupPciDomain(&Tbl, &NvmeBdf) == &Dom);

    HOST_CHECK(IommuMapScatterGather(&Dom, 0x80000000ULL, Sg, 2, IOMMU_MAP_READ | IOMMU_MAP_WRITE, &Pages) == 1);
    HOST_CHECK(Pages == 3U);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x80000000ULL, IOMMU_MAP_READ, &Phys) == 1 && Phys == 0x1000000ULL);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x80001000ULL, IOMMU_MAP_WRITE, &Phys) == 1 && Phys == 0x1001000ULL);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x80002000ULL, IOMMU_MAP_READ, &Phys) == 1 && Phys == 0x2000000ULL);

    /* Atomic rollback on mid-list invalid element */
    HOST_CHECK(IommuMapScatterGather(&Dom, 0x90000000ULL, BadSg, 2, IOMMU_MAP_READ, &Pages) == 0);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x90000000ULL, IOMMU_MAP_READ, &Phys) == 0);

    HOST_CHECK(IommuUnmapScatterGather(&Dom, 0x80000000ULL, 3U) == 1);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x80000000ULL, IOMMU_MAP_READ, &Phys) == 0);

    HOST_CHECK(IommuDetachPciDevice(&Tbl, &NvmeBdf) == 1);
    HOST_CHECK(IommuLookupPciDomain(&Tbl, &NvmeBdf) == NULL);

    HOST_CHECK_DONE();
}
