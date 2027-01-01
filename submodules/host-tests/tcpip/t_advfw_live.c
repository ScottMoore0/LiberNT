/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live fwpkclnt global WFP table + netsh advfirewall rule parser tests
 */

#include <hostcheck.h>
#include <string.h>
#include "fwpkclnt_engine.c"
#include "advfw_rule.c"

static void BuildIpv4Tcp(uint8_t Pkt[40], uint32_t Src, uint32_t Dst, uint16_t SrcPort, uint16_t DstPort)
{
    memset(Pkt, 0, 40);
    Pkt[0] = 0x45; Pkt[3] = 40; Pkt[9] = 6;
    Pkt[12] = (uint8_t)(Src >> 24); Pkt[13] = (uint8_t)(Src >> 16);
    Pkt[14] = (uint8_t)(Src >> 8);  Pkt[15] = (uint8_t)Src;
    Pkt[16] = (uint8_t)(Dst >> 24); Pkt[17] = (uint8_t)(Dst >> 16);
    Pkt[18] = (uint8_t)(Dst >> 8);  Pkt[19] = (uint8_t)Dst;
    Pkt[20] = (uint8_t)(SrcPort >> 8); Pkt[21] = (uint8_t)SrcPort;
    Pkt[22] = (uint8_t)(DstPort >> 8); Pkt[23] = (uint8_t)DstPort;
}

int main(void)
{
    const char *Args[] = {
        "name=BlockBadSubnetSmb",
        "dir=in",
        "action=block",
        "protocol=TCP",
        "localport=445",
        "remoteip=192.168.50.0/24"
    };
    const char *BadArgs[] = { "name=Bad", "dir=in", "action=block", "remoteip=999.1.1.1" };
    NETSH_ADVFW_PARSED_RULE Parsed;
    uint32_t Id = 0;
    uint8_t PktBlock[40], PktAllow[40];

    FwpTableInit(&FwpkclntGlobalTable, FWP_ACTION_PERMIT);

    HOST_CHECK(NetshAdvFwParseRule(6, Args, &Parsed) == 1);
    HOST_CHECK(strcmp(Parsed.Name, "BlockBadSubnetSmb") == 0);
    HOST_CHECK(Parsed.Filter.Direction == FWP_DIR_INBOUND);
    HOST_CHECK(Parsed.Filter.Action == FWP_ACTION_BLOCK);
    HOST_CHECK(Parsed.Filter.Protocol == 6U && Parsed.Filter.DstPortMin == 445U);
    HOST_CHECK(Parsed.Filter.SrcPrefixLen == 24U);

    HOST_CHECK(NetshAdvFwParseRule(4, BadArgs, &Parsed) == 0);

    HOST_CHECK(FwpkclntRegisterFilter(&Parsed.Filter, &Id) == 1 && Id != 0U);

    BuildIpv4Tcp(PktBlock, 0xC0A8320AU, 0x0A000001U, 51234U, 445U);
    BuildIpv4Tcp(PktAllow, 0xC0A8330AU, 0x0A000001U, 51234U, 445U);

    HOST_CHECK(FwpkclntClassifyIpv4(PktBlock, sizeof(PktBlock), FWP_DIR_INBOUND) == FWP_ACTION_BLOCK);
    HOST_CHECK(FwpkclntClassifyIpv4(PktAllow, sizeof(PktAllow), FWP_DIR_INBOUND) == FWP_ACTION_PERMIT);

    HOST_CHECK(FwpkclntRemoveFilter(Id) == 1);
    HOST_CHECK(FwpkclntClassifyIpv4(PktBlock, sizeof(PktBlock), FWP_DIR_INBOUND) == FWP_ACTION_PERMIT);

    HOST_CHECK_DONE();
}
