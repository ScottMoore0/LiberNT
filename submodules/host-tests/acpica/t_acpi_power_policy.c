/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ACPI S0ix, CPPC/HWP P-state scaling, and backlight curve unit tests
 */

#include <hostcheck.h>
#include "../../sdk/lib/drivers/acpipwr/power_policy.c"

int main(void)
{
    ACPI_CPPC_CAPS Caps = { 255U, 180U, 60U, 20U };
    const uint32_t Bcl[5] = { 10U, 25U, 50U, 75U, 100U };
    uint64_t Hwp;

    HOST_CHECK(AcpiFadtSupportsS0ix(ACPI_FADT_LOW_POWER_S0_IDLE) == 1);
    HOST_CHECK(AcpiFadtSupportsS0ix(0U) == 0);
    HOST_CHECK(AcpiCppcScaleDesiredPerf(&Caps, 0U) == 20U);
    HOST_CHECK(AcpiCppcScaleDesiredPerf(&Caps, 100U) == 255U);
    HOST_CHECK(AcpiCppcScaleDesiredPerf(&Caps, 50U) == 138U);

    Hwp = AcpiPackIntelHwpRequest(16U, 240U, 128U, 0x80U);
    HOST_CHECK((Hwp & 0xFFU) == 16U && ((Hwp >> 8) & 0xFFU) == 240U &&
               ((Hwp >> 16) & 0xFFU) == 128U && ((Hwp >> 24) & 0xFFU) == 0x80U);

    HOST_CHECK(AcpiMapBacklightLevel(Bcl, 5U, 68U) == 75U);
    HOST_CHECK(AcpiMapBacklightLevel(Bcl, 5U, 12U) == 10U);

    HOST_CHECK_DONE();
}
