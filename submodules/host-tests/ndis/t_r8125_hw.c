/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Realtek RTL8125/RTL8126/RTL8168 chip ID, link speed, multicast hash, and filter tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/network/dd/r8125/hardware.c"
#include <hostrt.h>

static ULONG EncodeXid(ULONG Xid)
{
    return (Xid & 0x7CFUL) << 20;
}

int main(void)
{
    BOOLEAN LinkUp = FALSE, FullDuplex = FALSE;
    ULONG64 Speed = 0;
    ULONG Mar0 = 0, Mar4 = 0;
    UCHAR AllHosts[1][R8125_ETH_ADDR_LEN] = { { 0x01, 0x00, 0x5E, 0x00, 0x00, 0x01 } };

    /* 1. Chip classification */
    HOST_CHECK(R8125ClassifyChip(EncodeXid(0x609)) == R8125Chip8125A);
    HOST_CHECK(R8125ClassifyChip(EncodeXid(0x641)) == R8125Chip8125B);
    HOST_CHECK(R8125ClassifyChip(EncodeXid(0x64A)) == R8125Chip8126A);
    HOST_CHECK(R8125ClassifyChip(EncodeXid(0x240)) == R8125Chip8136);
    HOST_CHECK(R8125ClassifyChip(EncodeXid(0x540)) == R8125Chip8168);
    HOST_CHECK(R8125Is8125Family(R8125Chip8125B));
    HOST_CHECK(R8125Is8125Family(R8125Chip8126A));
    HOST_CHECK(!R8125Is8125Family(R8125Chip8168));

    /* 2. Link speed & duplex decoding */
    R8125DecodePhyStatus(0, TRUE, &LinkUp, &FullDuplex, &Speed);
    HOST_CHECK(!LinkUp && Speed == 0);

    R8125DecodePhyStatus(R8125_PHY_LINK_UP | R8125_PHY_FULL_DUPLEX | R8125_PHY_2500M, TRUE, &LinkUp, &FullDuplex, &Speed);
    HOST_CHECK(LinkUp && FullDuplex && Speed == 2500000000ULL);

    R8125DecodePhyStatus(R8125_PHY_LINK_UP | R8125_PHY_FULL_DUPLEX | R8125_PHY_5000M, TRUE, &LinkUp, &FullDuplex, &Speed);
    HOST_CHECK(LinkUp && FullDuplex && Speed == 5000000000ULL);

    R8125DecodePhyStatus(R8125_PHY_LINK_UP | R8125_PHY_FULL_DUPLEX | R8125_PHY_1000M, FALSE, &LinkUp, &FullDuplex, &Speed);
    HOST_CHECK(LinkUp && FullDuplex && Speed == 1000000000ULL);

    R8125DecodePhyStatus(R8125_PHY_LINK_UP | R8125_PHY_100M, FALSE, &LinkUp, &FullDuplex, &Speed);
    HOST_CHECK(LinkUp && !FullDuplex && Speed == 100000000ULL);

    /* 3. Multicast hash sets exactly 1 bit for 01-00-5e-00-00-01 */
    R8125ComputeMulticastHash(AllHosts, 1, &Mar0, &Mar4);
    HOST_CHECK((Mar0 != 0) ^ (Mar4 != 0));
    HOST_CHECK(__builtin_popcount(Mar0) + __builtin_popcount(Mar4) == 1);

    /* 4. Packet filter encoding */
    ULONG Rcr = R8125BuildRcr(NDIS_PACKET_TYPE_DIRECTED | NDIS_PACKET_TYPE_BROADCAST | NDIS_PACKET_TYPE_MULTICAST);
    HOST_CHECK((Rcr & (R8125_RCR_APM | R8125_RCR_AB | R8125_RCR_AM)) == (R8125_RCR_APM | R8125_RCR_AB | R8125_RCR_AM));
    HOST_CHECK((Rcr & R8125_RCR_AAP) == 0);
    HOST_CHECK((R8125BuildRcr(NDIS_PACKET_TYPE_PROMISCUOUS) & R8125_RCR_AAP) != 0);

    return HOST_CHECK_DONE();
}
