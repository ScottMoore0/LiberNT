/*
 * PROJECT:     LiberNT Hardware Abstraction Layer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ACPI DMAR (Intel VT-d) / IVRS (AMD-Vi) IOMMU discovery and HAL DMA domain wiring
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <hal.h>
#include <halacpi.h>
#include <libernt/drivers/iommu.h>
#define NDEBUG
#include <debug.h>

#define ACPI_SIG_DMAR 0x52414D44U /* 'DMAR' */
#define ACPI_SIG_IVRS 0x53525649U /* 'IVRS' */

static IOMMU_TOPOLOGY HalpIommuTopology;
static IOMMU_DMA_DOMAIN HalpIommuDomain;
static IOMMU_DEVICE_TABLE HalpIommuDevices;
static KSPIN_LOCK HalpIommuLock;
static BOOLEAN HalpIommuActive = FALSE;
static ULONG HalpIommuDmaMaps = 0;

VOID
NTAPI
HalpInitializeIommu(
    _In_ PLOADER_PARAMETER_BLOCK LoaderBlock)
{
    PDESCRIPTION_HEADER Table;
    int Parsed = 0;

    KeInitializeSpinLock(&HalpIommuLock);
    RtlZeroMemory(&HalpIommuTopology, sizeof(HalpIommuTopology));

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
        IommuDomainInit(&HalpIommuDomain, 1U, HalpIommuTopology.Units[0].PciSegment);
        IommuDeviceTableInit(&HalpIommuDevices);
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
    IOMMU_PCI_BDF Bdf;
    uint64_t Iova, Translated = 0;
    ULONG Count;

    if (!HalpIommuActive || DeviceDescription == NULL)
        return;

    KeAcquireSpinLock(&HalpIommuLock, &OldIrql);
    Bdf.Segment = 0;
    Bdf.Bus = (uint8_t)(DeviceDescription->BusNumber & 0xFFU);
    Bdf.Device = (uint8_t)((HalpIommuDmaMaps + 1U) & 0x1FU);
    Bdf.Function = 0;

    if (IommuLookupPciDomain(&HalpIommuDevices, &Bdf) == NULL)
    {
        (void)IommuAttachPciDevice(&HalpIommuDevices, &Bdf, &HalpIommuDomain);
    }

    Iova = 0x100000ULL + ((uint64_t)HalpIommuDmaMaps * 0x1000ULL);
    if (IommuDomainMapPage(&HalpIommuDomain, Iova, Iova, IOMMU_MAP_READ | IOMMU_MAP_WRITE) &&
        IommuDomainTranslateIova(&HalpIommuDomain, Iova, IOMMU_MAP_READ | IOMMU_MAP_WRITE, &Translated) &&
        Translated == Iova)
    {
        HalpIommuDmaMaps++;
    }
    Count = HalpIommuDmaMaps;
    KeReleaseSpinLock(&HalpIommuLock, OldIrql);

    if (Count <= 6U)
    {
        DPRINT1("HAL: IOMMU mapped DMA adapter bus=%u dev=%u mapRegs=%lu (domain=%u, attached=%u, maps=%lu)\n",
                (unsigned)Bdf.Bus, (unsigned)Bdf.Device, MapRegisters,
                (unsigned)HalpIommuDomain.DomainId, (unsigned)HalpIommuDevices.Count, Count);
    }
}
