/*
 * PROJECT:     LiberNT Hardware Abstraction Layer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ACPI DMAR (Intel VT-d) / IVRS (AMD-Vi) IOMMU discovery and HAL DMA domain wiring
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <hal.h>
#include <halacpi.h>
#include <libernt/drivers/iommu.h>
#include "../iommu/dma_protect.h"
#define NDEBUG
#include <debug.h>

#define ACPI_SIG_DMAR 0x52414D44U
#define ACPI_SIG_IVRS 0x53525649U

#define HALP_IOMMU_APERTURE_BASE   0x00100000ULL
#define HALP_IOMMU_APERTURE_LENGTH 0x10000000ULL

static IOMMU_TOPOLOGY HalpIommuTopology;
static HAL_IOMMU_ENGINE HalpIommuProtectEngine;
static KSPIN_LOCK HalpIommuLock;
static BOOLEAN HalpIommuActive = FALSE;
static BOOLEAN HalpIommuCrossChecked = FALSE;
static ULONG HalpIommuDmaMaps = 0;
static uint64_t HalpIommuFirstIova = 0ULL;

VOID
NTAPI
HalpInitializeIommu(
    _In_ PLOADER_PARAMETER_BLOCK LoaderBlock)
{
    PDESCRIPTION_HEADER Table;
    int Parsed = 0;

    KeInitializeSpinLock(&HalpIommuLock);
    RtlZeroMemory(&HalpIommuTopology, sizeof(HalpIommuTopology));
    HalIommuEngineInit(&HalpIommuProtectEngine);
    HalpIommuCrossChecked = FALSE;
    HalpIommuDmaMaps = 0;
    HalpIommuFirstIova = 0ULL;

    Table = HalpAcpiGetTable(LoaderBlock, ACPI_SIG_DMAR);
    if (Table != NULL && Table->Length >= 48U)
    {
        Parsed = IommuParseDmarTable((const uint8_t *)Table, Table->Length, &HalpIommuTopology);
    }
    if (!Parsed)
    {
        Table = HalpAcpiGetTable(LoaderBlock, ACPI_SIG_IVRS);
        if (Table != NULL && Table->Length >= 48U)
        {
            Parsed = IommuParseIvrsTable((const uint8_t *)Table, Table->Length, &HalpIommuTopology);
        }
    }

    if (Parsed && HalpIommuTopology.UnitCount > 0U)
    {
        HalpIommuActive = TRUE;
        DPRINT1("HAL: Hardware IOMMU active (%s, units=%u, HAW=%u, reg=0x%I64x)\n",
                (HalpIommuTopology.Type == IOMMU_TYPE_INTEL_VTD) ? "Intel VT-d DMAR" : "AMD-Vi IVRS",
                HalpIommuTopology.UnitCount,
                HalpIommuTopology.HostAddressWidth,
                HalpIommuTopology.Units[0].RegisterBase);
    }
}

VOID
NTAPI
HalpIommuRegisterDmaAdapter(
    _In_ PDEVICE_DESCRIPTION DeviceDescription,
    _In_ ULONG MapRegisters)
{
    KIRQL OldIrql;
    HAL_IOMMU_BDF Bdf;
    HAL_IOMMU_FAULT_RECORD Fault;
    uint16_t DomainId;
    uint64_t Iova;
    uint64_t CrossPhys = 0ULL;
    uint32_t CrossFault = HAL_IOMMU_FAULT_NONE;
    ULONG Count = 0;
    BOOLEAN LogCross = FALSE;

    if (!HalpIommuActive || DeviceDescription == NULL)
        return;

    KeAcquireSpinLock(&HalpIommuLock, &OldIrql);
    if (HalpIommuDmaMaps < HAL_IOMMU_MAX_DOMAINS)
    {
        DomainId = (uint16_t)(HalpIommuDmaMaps + 1U);
        Bdf.Segment = HalpIommuTopology.Units[0].PciSegment;
        Bdf.Bus = (uint8_t)(DeviceDescription->BusNumber & 0xFFU);
        Bdf.Device = (uint8_t)(DomainId & 0x1FU);
        Bdf.Function = 0U;
        Iova = HALP_IOMMU_APERTURE_BASE + ((uint64_t)HalpIommuDmaMaps * HAL_IOMMU_PAGE_SIZE);

        if (HalIommuProvisionIsolatedDevice(&HalpIommuProtectEngine,
                                            &Bdf,
                                            DomainId,
                                            HALP_IOMMU_APERTURE_BASE,
                                            HALP_IOMMU_APERTURE_LENGTH,
                                            Iova,
                                            Iova,
                                            HAL_IOMMU_PERM_READ | HAL_IOMMU_PERM_WRITE))
        {
            if (HalpIommuDmaMaps == 0U)
            {
                HalpIommuFirstIova = Iova;
            }
            else if (!HalpIommuCrossChecked)
            {
                CrossFault = HalIommuDmaTranslate(&HalpIommuProtectEngine,
                                                  &Bdf,
                                                  HalpIommuFirstIova,
                                                  HAL_IOMMU_PERM_READ,
                                                  &CrossPhys);
                RtlZeroMemory(&Fault, sizeof(Fault));
                (void)HalIommuPopFault(&HalpIommuProtectEngine, &Fault);
                HalpIommuCrossChecked = TRUE;
                LogCross = TRUE;
            }
            HalpIommuDmaMaps++;
        }
        Count = HalpIommuDmaMaps;
    }
    KeReleaseSpinLock(&HalpIommuLock, OldIrql);

    if (Count > 0U && Count <= 6U)
    {
        DPRINT1("HAL: IOMMU mapped isolated DMA adapter bus=%u dev=%u mapRegs=%lu (domain=%u, domains=%u, attached=%u)\n",
                (unsigned)Bdf.Bus, (unsigned)Bdf.Device, MapRegisters,
                (unsigned)DomainId, (unsigned)HalpIommuProtectEngine.DomainCount,
                (unsigned)HalpIommuProtectEngine.AttachedCount);
    }
    if (LogCross)
    {
        DPRINT1("HAL: IOMMU Kernel DMA Protection cross-BDF probe fault=%u (seq=%I64u, domain=%u)\n",
                (unsigned)CrossFault, Fault.Sequence, (unsigned)Fault.DomainId);
    }
}
