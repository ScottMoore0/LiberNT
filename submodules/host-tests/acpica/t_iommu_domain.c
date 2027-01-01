/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     IOMMU DMA remapping domain IOVA translation and fault isolation tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../sdk/lib/drivers/iommu/iommu_domain.c"

int main(void)
{
    IOMMU_DMA_DOMAIN Dom;
    uint64_t Phys = 0;

    IommuDomainInit(&Dom, 1, 0);
    HOST_CHECK(IommuDomainMapPage(&Dom, 0x00100000ULL, 0x20004000ULL, IOMMU_MAP_READ) == 1);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x00100123ULL, IOMMU_MAP_READ, &Phys) == 1);
    HOST_CHECK(Phys == 0x20004123ULL);

    /* Write access to read-only DMA page must fault */
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x00100123ULL, IOMMU_MAP_WRITE, &Phys) == 0);
    /* Unmapped IOVA must fault */
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x00200000ULL, IOMMU_MAP_READ, &Phys) == 0);

    HOST_CHECK(IommuDomainUnmapPage(&Dom, 0x00100000ULL) == 1);
    HOST_CHECK(IommuDomainTranslateIova(&Dom, 0x00100123ULL, IOMMU_MAP_READ, &Phys) == 0);
    HOST_CHECK(Dom.MappingCount == 0U);

    HOST_CHECK_DONE();
}
