/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live IPv4/TCP/UDP wire parser and WFP filter evaluation tests
 */

#include <hostcheck.h>
#include <string.h>
#include "fwpkclnt_engine.c"

int main(void)
{
    FWP_FILTER_TABLE Table;
    FWP_FILTER_RULE Rule;
    uint32_t Id = 0;
    /* Minimal valid IPv4 + TCP packet: 10.0.2.15:54321 -> 192.168.1.50:445 */
    uint8_t TcpSmbPkt[40] = {
        0x45, 0x00, 0x00, 0x28, 0x00, 0x01, 0x00, 0x00, 0x40, 0x06, 0x00, 0x00,
        10, 0, 2, 15,
        192, 168, 1, 50,
        0xD4, 0x31, 0x01, 0xBD, /* sport=54321, dport=445 */
        0
    };
    uint8_t TruncPkt[12] = { 0x45, 0 };

    FwpTableInit(&Table, FWP_ACTION_PERMIT);
    memset(&Rule, 0, sizeof(Rule));
    Rule.Weight = 100;
    Rule.Action = FWP_ACTION_BLOCK;
    Rule.Direction = FWP_DIR_INBOUND;
    Rule.Protocol = 6; /* TCP */
    Rule.DstPortMin = 445;
    Rule.DstPortMax = 445;
    HOST_CHECK(FwpTableAddFilter(&Table, &Rule, &Id) == 1);

    HOST_CHECK(FwpEvaluateIpv4Packet(&Table, TcpSmbPkt, sizeof(TcpSmbPkt), FWP_DIR_INBOUND) == FWP_ACTION_BLOCK);
    HOST_CHECK(FwpEvaluateIpv4Packet(&Table, TcpSmbPkt, sizeof(TcpSmbPkt), FWP_DIR_OUTBOUND) == FWP_ACTION_PERMIT);
    HOST_CHECK(FwpEvaluateIpv4Packet(&Table, TruncPkt, sizeof(TruncPkt), FWP_DIR_INBOUND) == FWP_ACTION_BLOCK);

    HOST_CHECK_DONE();
}
