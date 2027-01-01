/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Intel I225/I226 (igc) 2.5GbE hardware core unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../drivers/network/dd/igc/hardware.c"

int main(void)
{
    IGC_LINK_STATE Link;
    uint8_t Mac[6];
    IGC_ADV_TX_DESC Desc;

    HOST_CHECK(IgcIsSupportedDeviceId(0x8086U, 0x15F3U) == 1);
    HOST_CHECK(IgcIsSupportedDeviceId(0x8086U, 0x125CU) == 1);
    HOST_CHECK(IgcIsSupportedDeviceId(0x10ECU, 0x8125U) == 0);

    IgcDecodeLinkStatus(IGC_STATUS_LU | IGC_STATUS_FD | IGC_STATUS_SPEED_2500, &Link);
    HOST_CHECK(Link.LinkUp == 1U && Link.FullDuplex == 1U && Link.SpeedMbps == 2500U);
    IgcDecodeLinkStatus(IGC_STATUS_LU | IGC_STATUS_FD | IGC_STATUS_SPEED_1000, &Link);
    HOST_CHECK(Link.SpeedMbps == 1000U);
    IgcDecodeLinkStatus(0U, &Link);
    HOST_CHECK(Link.LinkUp == 0U && Link.SpeedMbps == 0U);

    IgcExtractMacFromRalRah(0x44332211U, 0x80006655U, Mac);
    HOST_CHECK(Mac[0] == 0x11 && Mac[1] == 0x22 && Mac[2] == 0x33 && Mac[3] == 0x44 && Mac[4] == 0x55 && Mac[5] == 0x66);

    HOST_CHECK(IgcBuildAdvTxDesc(&Desc, 0x100000ULL, 1514U, 1U) == 1);
    HOST_CHECK(Desc.BufferAddr == 0x100000ULL && (Desc.CmdTypeLen & IGC_TXD_CMD_EOP));
    HOST_CHECK(IgcBuildAdvTxDesc(&Desc, 0ULL, 1514U, 0U) == 0);

    HOST_CHECK_DONE();
}
