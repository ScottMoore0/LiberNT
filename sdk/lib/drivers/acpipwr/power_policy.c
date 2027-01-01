/*
 * PROJECT:     LiberNT ACPI Modern Power Management Library
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ACPI 6.5 S0ix (Low Power S0 Idle), CPPC/HWP scaling, and _BCL/_BCM backlight curves
 */

#include <libernt/drivers/acpipwr.h>

int AcpiFadtSupportsS0ix(uint32_t FadtFlags)
{
    return (FadtFlags & ACPI_FADT_LOW_POWER_S0_IDLE) ? 1 : 0;
}

uint32_t AcpiCppcScaleDesiredPerf(const ACPI_CPPC_CAPS *Caps, uint32_t UtilizationPct)
{
    uint32_t Span;

    if (!Caps || Caps->HighestPerf < Caps->LowestPerf)
        return 0;
    if (UtilizationPct > 100U)
        UtilizationPct = 100U;
    Span = Caps->HighestPerf - Caps->LowestPerf;
    return Caps->LowestPerf + (Span * UtilizationPct + 50U) / 100U;
}

uint64_t AcpiPackIntelHwpRequest(uint8_t MinPerf, uint8_t MaxPerf, uint8_t DesiredPerf, uint8_t Epp)
{
    /* Intel SDM Vol 3 §15.4.4 IA32_HWP_REQUEST: [7:0] Min, [15:8] Max, [23:16] Desired, [31:24] EPP */
    if (MaxPerf < MinPerf)
        MaxPerf = MinPerf;
    return (uint64_t)MinPerf | ((uint64_t)MaxPerf << 8) |
           ((uint64_t)DesiredPerf << 16) | ((uint64_t)Epp << 24);
}

uint32_t AcpiMapBacklightLevel(const uint32_t *BclLevels, size_t Count, uint32_t RequestedPct)
{
    size_t i;
    uint32_t Best;
    uint32_t BestDiff;

    if (!BclLevels || Count == 0U)
        return (RequestedPct > 100U) ? 100U : RequestedPct;
    if (RequestedPct > 100U)
        RequestedPct = 100U;

    Best = BclLevels[0];
    BestDiff = (Best > RequestedPct) ? (Best - RequestedPct) : (RequestedPct - Best);
    for (i = 1U; i < Count; ++i)
    {
        uint32_t v = BclLevels[i];
        uint32_t d = (v > RequestedPct) ? (v - RequestedPct) : (RequestedPct - v);
        if (d < BestDiff)
        {
            Best = v;
            BestDiff = d;
        }
    }
    return Best;
}
