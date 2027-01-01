/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Intel Wi-Fi 6/6E/7 (iwlwifi) TLV firmware parser and TFH ring tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../drivers/network/dd/iwlwifi/fw_tlv.c"

static void Put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU); p[3] = (uint8_t)(v >> 24);
}

int main(void)
{
    uint8_t Fw[104];
    IWL_FW_SUMMARY Sum;
    IWL_TFH_TFD Tfd;
    uint64_t Addrs[2] = { 0x10000ULL, 0x20000ULL };
    uint16_t Lens[2] = { 64U, 128U };

    HOST_CHECK(IwlIsSupportedPciDevice(0x8086U, IWL_DEV_AX210) == 1);
    HOST_CHECK(IwlIsSupportedPciDevice(0x8086U, IWL_DEV_BE200) == 1);
    HOST_CHECK(IwlIsSupportedPciDevice(0x14E4U, 0x43A0U) == 0);

    memset(Fw, 0, sizeof(Fw));
    Put32(Fw + 4, IWL_TLV_UCODE_MAGIC);
    Put32(Fw + 68, 89U);
    /* TLV 1: SEC_RT len=8 */
    Put32(Fw + 72, IWL_UCODE_TLV_SEC_RT); Put32(Fw + 76, 8U);
    /* TLV 2: CAPA len=8 */
    Put32(Fw + 88, IWL_UCODE_TLV_CAPA);   Put32(Fw + 92, 8U);

    HOST_CHECK(IwlParseTlvFirmware(Fw, sizeof(Fw), &Sum) == 1);
    HOST_CHECK(Sum.BuildVer == 89U && Sum.RtSections == 1U && Sum.HasCapaTlv == 1U);

    HOST_CHECK(IwlTfhBuildTfd(&Tfd, Addrs, Lens, 2U) == 1);
    HOST_CHECK(Tfd.NumTbs == 2U && Tfd.Tbs[1].TbLen == 128U);
    HOST_CHECK(IwlTfhBuildTfd(&Tfd, Addrs, Lens, 0U) == 0);

    HOST_CHECK_DONE();
}
