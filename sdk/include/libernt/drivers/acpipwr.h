/*
 * PROJECT:     LiberNT ACPI Modern Power Management Library
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ACPI 6.5 S0ix (Low Power S0 Idle), CPPC/HWP scaling, and _BCL/_BCM backlight curves
 */

#ifndef _LIBERNT_DRIVERS_ACPIPWR_H_
#define _LIBERNT_DRIVERS_ACPIPWR_H_

#include <stdint.h>
#include <stddef.h>

#define ACPI_FADT_LOW_POWER_S0_IDLE (1U << 21)

typedef struct _ACPI_CPPC_CAPS
{
    uint32_t HighestPerf;
    uint32_t NominalPerf;
    uint32_t LowestNonlinearPerf;
    uint32_t LowestPerf;
} ACPI_CPPC_CAPS;

int AcpiFadtSupportsS0ix(uint32_t FadtFlags);
uint32_t AcpiCppcScaleDesiredPerf(const ACPI_CPPC_CAPS *Caps, uint32_t UtilizationPct);
uint64_t AcpiPackIntelHwpRequest(uint8_t MinPerf, uint8_t MaxPerf, uint8_t DesiredPerf, uint8_t Epp);
uint32_t AcpiMapBacklightLevel(const uint32_t *BclLevels, size_t Count, uint32_t RequestedPct);

#endif /* _LIBERNT_DRIVERS_ACPIPWR_H_ */
