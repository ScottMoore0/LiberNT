/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     USB4 / Thunderbolt NHI control packet framing and CRC-32C unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../drivers/bus/usb4nhi/nhi_core.c"

int main(void)
{
    USB4_CFG_REQ_PKT Pkt;

    /* Standard RFC 3720 CRC-32C check value for "123456789" == 0xE3069283 */
    HOST_CHECK(Usb4Crc32c((const uint8_t *)"123456789", 9U) == 0xE3069283U);

    HOST_CHECK(Usb4BuildReadReq(0x0000000000000103ULL, USB4_CS_ROUTER, 0U, 0U, 4U, 1U, &Pkt) == 1);
    HOST_CHECK(Usb4VerifyCfgPacket(&Pkt) == 1);
    Pkt.RouteLo ^= 1U;
    HOST_CHECK(Usb4VerifyCfgPacket(&Pkt) == 0);

    HOST_CHECK_DONE();
}
