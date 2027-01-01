/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify WFP 5-tuple CIDR/port-range classification and weight priority arbitration
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/network/fwpkclnt/fwpkclnt_engine.c"
#include <hostcheck.h>

int main(void)
{
    FWP_FILTER_TABLE Tbl;
    FWP_FILTER_RULE R;
    FWP_PACKET_META Pkt;
    uint32_t IdBlock = 0, IdPermit = 0, Match = 0;

    FwpTableInit(&Tbl, FWP_ACTION_PERMIT);

    /* Low-weight rule: block all inbound TCP 445 (SMB) */
    memset(&R, 0, sizeof(R));
    R.Weight = 100; R.Action = FWP_ACTION_BLOCK; R.Direction = FWP_DIR_INBOUND;
    R.Protocol = 6; R.DstPortMin = 445; R.DstPortMax = 445;
    HOST_CHECK(FwpTableAddFilter(&Tbl, &R, &IdBlock) == 1);

    /* High-weight rule: permit inbound TCP 445 from corporate LAN 10.20.0.0/16 */
    memset(&R, 0, sizeof(R));
    R.Weight = 500; R.Action = FWP_ACTION_PERMIT; R.Direction = FWP_DIR_INBOUND;
    R.Protocol = 6; R.SrcIpv4 = 0x0A140000U; R.SrcPrefixLen = 16; R.DstPortMin = 445; R.DstPortMax = 445;
    HOST_CHECK(FwpTableAddFilter(&Tbl, &R, &IdPermit) == 1);

    /* External IP -> blocked by low-weight rule */
    memset(&Pkt, 0, sizeof(Pkt));
    Pkt.Direction = FWP_DIR_INBOUND; Pkt.Protocol = 6; Pkt.SrcIpv4 = 0xCB007105U; Pkt.DstPort = 445;
    HOST_CHECK(FwpTableClassify(&Tbl, &Pkt, &Match) == FWP_ACTION_BLOCK && Match == IdBlock);

    /* Corporate LAN IP -> permitted by higher-weight rule */
    Pkt.SrcIpv4 = 0x0A140509U;
    HOST_CHECK(FwpTableClassify(&Tbl, &Pkt, &Match) == FWP_ACTION_PERMIT && Match == IdPermit);

    /* Remove high-weight permit -> falls back to block */
    HOST_CHECK(FwpTableRemoveFilter(&Tbl, IdPermit) == 1);
    HOST_CHECK(FwpTableClassify(&Tbl, &Pkt, &Match) == FWP_ACTION_BLOCK && Match == IdBlock);

    return HOST_CHECK_DONE();
}
