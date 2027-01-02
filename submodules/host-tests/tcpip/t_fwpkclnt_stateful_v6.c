/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Stateful WFP connection tracking and IPv6 CIDR/extension-header filtering tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "drivers/network/fwpkclnt/fwpkclnt_engine.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

static void BuildIpv4Tcp(uint8_t *Buf, uint32_t Src, uint32_t Dst, uint16_t Sport, uint16_t Dport, uint8_t Flags)
{
    memset(Buf, 0, 40U);
    Buf[0] = 0x45U;
    Buf[3] = 40U;
    Buf[9] = 6U;
    Buf[12] = (uint8_t)(Src >> 24); Buf[13] = (uint8_t)(Src >> 16);
    Buf[14] = (uint8_t)(Src >> 8);  Buf[15] = (uint8_t)Src;
    Buf[16] = (uint8_t)(Dst >> 24); Buf[17] = (uint8_t)(Dst >> 16);
    Buf[18] = (uint8_t)(Dst >> 8);  Buf[19] = (uint8_t)Dst;
    Buf[20] = (uint8_t)(Sport >> 8); Buf[21] = (uint8_t)Sport;
    Buf[22] = (uint8_t)(Dport >> 8); Buf[23] = (uint8_t)Dport;
    Buf[32] = 0x50U;
    Buf[33] = Flags;
}

static size_t BuildIpv6TcpWithHopExt(uint8_t *Buf, const uint8_t Src[16], const uint8_t Dst[16],
                                     uint16_t Sport, uint16_t Dport, int WithExt)
{
    size_t Off = 40U;
    memset(Buf, 0, 96U);
    Buf[0] = 0x60U;
    Buf[6] = WithExt ? 0U : 6U; /* Hop-by-Hop or TCP */
    Buf[7] = 64U;
    memcpy(Buf + 8U, Src, 16U);
    memcpy(Buf + 24U, Dst, 16U);
    if (WithExt)
    {
        Buf[Off] = 6U;     /* NextHdr = TCP */
        Buf[Off + 1U] = 0; /* 8 bytes */
        Off += 8U;
    }
    Buf[Off] = (uint8_t)(Sport >> 8); Buf[Off + 1U] = (uint8_t)Sport;
    Buf[Off + 2U] = (uint8_t)(Dport >> 8); Buf[Off + 3U] = (uint8_t)Dport;
    Buf[Off + 12U] = 0x50U;
    Buf[Off + 13U] = FWP_TCP_FLAG_SYN;
    return Off + 20U;
}

int main(void)
{
    FWP_FILTER_TABLE T4;
    FWP_FILTER_RULE R4;
    FWP_CONNTRACK_TABLE Ct;
    FWP_FILTER_TABLE_V6 T6;
    FWP_FILTER_RULE_V6 R6;
    FWP_PACKET_META_V6 M6;
    uint8_t Pkt[96];
    uint32_t Id = 0U;
    const uint8_t SrcV6[16] = { 0x20,0x01,0x0d,0xb8,0x00,0x01,0x00,0x00,0,0,0,0,0,0,0,1 };
    const uint8_t DstV6[16] = { 0x20,0x01,0x0d,0xb8,0x00,0x02,0x00,0x00,0,0,0,0,0,0,0,9 };
    const uint8_t NetV6[16] = { 0x20,0x01,0x0d,0xb8,0x00,0x02,0x00,0x00,0,0,0,0,0,0,0,0 };
    size_t Len;

    /* 1. Stateful IPv4 conntrack: default BLOCK, outbound HTTPS allowed -> return inbound allowed */
    FwpTableInit(&T4, FWP_ACTION_BLOCK);
    FwpConntrackInit(&Ct);
    memset(&R4, 0, sizeof(R4));
    R4.Direction = FWP_DIR_OUTBOUND;
    R4.Protocol = 6U;
    R4.DstPortMin = 443U;
    R4.DstPortMax = 443U;
    R4.Weight = 100ULL;
    R4.Action = FWP_ACTION_PERMIT;
    CHECK(FwpTableAddFilter(&T4, &R4, &Id) == 1);

    /* Unsolicited inbound packet is blocked */
    BuildIpv4Tcp(Pkt, 0x01010101U, 0x0A000002U, 443U, 51000U, FWP_TCP_FLAG_SYN | FWP_TCP_FLAG_ACK);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_INBOUND, 100ULL) == FWP_ACTION_BLOCK);

    /* Outbound SYN to 443 is permitted and creates conntrack entry */
    BuildIpv4Tcp(Pkt, 0x0A000002U, 0x01010101U, 51000U, 443U, FWP_TCP_FLAG_SYN);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_OUTBOUND, 100ULL) == FWP_ACTION_PERMIT);
    CHECK(Ct.ActiveCount == 1U);

    /* Matching return SYN-ACK is permitted via conntrack */
    BuildIpv4Tcp(Pkt, 0x01010101U, 0x0A000002U, 443U, 51000U, FWP_TCP_FLAG_SYN | FWP_TCP_FLAG_ACK);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_INBOUND, 105ULL) == FWP_ACTION_PERMIT);

    /* Wrong port is still blocked */
    BuildIpv4Tcp(Pkt, 0x01010101U, 0x0A000002U, 443U, 51001U, FWP_TCP_FLAG_ACK);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_INBOUND, 106ULL) == FWP_ACTION_BLOCK);

    /* Inbound RST tears down conntrack state immediately */
    BuildIpv4Tcp(Pkt, 0x01010101U, 0x0A000002U, 443U, 51000U, FWP_TCP_FLAG_RST);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_INBOUND, 110ULL) == FWP_ACTION_PERMIT);
    CHECK(Ct.ActiveCount == 0U);
    BuildIpv4Tcp(Pkt, 0x01010101U, 0x0A000002U, 443U, 51000U, FWP_TCP_FLAG_ACK);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_INBOUND, 111ULL) == FWP_ACTION_BLOCK);

    /* Idle expiry reaps stale flows */
    BuildIpv4Tcp(Pkt, 0x0A000002U, 0x08080808U, 52000U, 443U, FWP_TCP_FLAG_SYN);
    CHECK(FwpEvaluateIpv4Stateful(&T4, &Ct, Pkt, 40U, FWP_DIR_OUTBOUND, 200ULL) == FWP_ACTION_PERMIT);
    CHECK(FwpConntrackExpire(&Ct, 250ULL, 100ULL) == 0U);
    CHECK(FwpConntrackExpire(&Ct, 300ULL, 100ULL) == 1U);
    CHECK(Ct.ActiveCount == 0U);

    /* 2. IPv6 CIDR (/48) + source/dest port ranges + extension header skipping */
    FwpTableV6Init(&T6, FWP_ACTION_PERMIT);
    memset(&R6, 0, sizeof(R6));
    R6.Direction = FWP_DIR_OUTBOUND;
    R6.Protocol = 6U;
    R6.DstPrefixLen = 129U; /* Invalid > 128 rejected */
    R6.Action = FWP_ACTION_BLOCK;
    CHECK(FwpTableV6AddFilter(&T6, &R6, &Id) == 0);

    R6.DstPrefixLen = 48U;
    memcpy(R6.DstIpv6, NetV6, 16U);
    R6.SrcPortMin = 40000U;
    R6.SrcPortMax = 60000U;
    R6.DstPortMin = 8000U;
    R6.DstPortMax = 8080U;
    R6.Weight = 50ULL;
    CHECK(FwpTableV6AddFilter(&T6, &R6, &Id) == 1 && Id == 1U);

    Len = BuildIpv6TcpWithHopExt(Pkt, SrcV6, DstV6, 45000U, 8080U, 1);
    CHECK(FwpParseIpv6Packet(Pkt, Len, FWP_DIR_OUTBOUND, &M6) == 1);
    CHECK(M6.Protocol == 6U && M6.SrcPort == 45000U && M6.DstPort == 8080U);
    CHECK(FwpEvaluateIpv6Packet(&T6, Pkt, Len, FWP_DIR_OUTBOUND) == FWP_ACTION_BLOCK);

    /* Outside SrcPort range -> PERMIT */
    Len = BuildIpv6TcpWithHopExt(Pkt, SrcV6, DstV6, 1234U, 8080U, 1);
    CHECK(FwpEvaluateIpv6Packet(&T6, Pkt, Len, FWP_DIR_OUTBOUND) == FWP_ACTION_PERMIT);

    /* Truncated IPv6 extension header fails parse safely */
    Len = BuildIpv6TcpWithHopExt(Pkt, SrcV6, DstV6, 45000U, 8080U, 1);
    Pkt[41] = 20U; /* Claims 168-byte extension header exceeding packet length */
    CHECK(FwpParseIpv6Packet(Pkt, Len, FWP_DIR_OUTBOUND, &M6) == 0);

    /* Remove IPv6 filter restores default PERMIT */
    CHECK(FwpTableV6RemoveFilter(&T6, Id) == 1 && T6.ActiveCount == 0U);
    Len = BuildIpv6TcpWithHopExt(Pkt, SrcV6, DstV6, 45000U, 8080U, 0);
    CHECK(FwpEvaluateIpv6Packet(&T6, Pkt, Len, FWP_DIR_OUTBOUND) == FWP_ACTION_PERMIT);


    {
        FWP_FILTER_RULE OutRule;
        FWP_FILTER_RULE InBlock;
        FWP_FILTER_RULE_V6 RuleV6;
        FWP_FILTER_STATS Stats;
        FWP_CONNTRACK_STATS CtStats;
        uint32_t RuleId = 0U;

        FwpkclntClearFilters();
        FwpkclntClearFiltersV6();
        FwpTableInit(&FwpkclntGlobalTable, FWP_ACTION_BLOCK);

        memset(&OutRule, 0, sizeof(OutRule));
        OutRule.Action = FWP_ACTION_PERMIT;
        OutRule.Direction = FWP_DIR_OUTBOUND;
        OutRule.Protocol = 6U;
        OutRule.DstPortMin = 443U;
        OutRule.DstPortMax = 443U;
        OutRule.Weight = 10ULL;
        CHECK(FwpkclntRegisterFilter(&OutRule, &RuleId) == 1 && RuleId == 1U);

        BuildIpv4Tcp(Pkt, 0x0A00020FU, 0x0A000202U, 51000U, 443U, FWP_TCP_FLAG_SYN);
        Len = 40U;
        CHECK(FwpkclntClassifyIpv4Stateful(Pkt, Len, FWP_DIR_OUTBOUND, 1000ULL) == FWP_ACTION_PERMIT);

        BuildIpv4Tcp(Pkt, 0x0A000202U, 0x0A00020FU, 443U, 51000U, FWP_TCP_FLAG_SYN | FWP_TCP_FLAG_ACK);
        Len = 40U;
        CHECK(FwpkclntClassifyIpv4Stateful(Pkt, Len, FWP_DIR_INBOUND, 1010ULL) == FWP_ACTION_PERMIT);

        FwpkclntGetStats(&Stats);
        FwpkclntGetConntrackStats(&CtStats);
        CHECK(Stats.PacketsEvaluated == 2ULL && Stats.PacketsPermitted == 2ULL && Stats.PacketsBlocked == 0ULL);
        CHECK(CtStats.ActiveFlows == 1U && CtStats.TrackedOutbound == 1ULL && CtStats.PermittedReturn == 1ULL);

        memset(&InBlock, 0, sizeof(InBlock));
        InBlock.Action = FWP_ACTION_BLOCK;
        InBlock.Direction = FWP_DIR_INBOUND;
        InBlock.Protocol = 6U;
        InBlock.DstPortMin = 51000U;
        InBlock.DstPortMax = 51000U;
        InBlock.Weight = 50ULL;
        CHECK(FwpkclntRegisterFilter(&InBlock, &RuleId) == 1);
        CHECK(FwpkclntClassifyIpv4Stateful(Pkt, Len, FWP_DIR_INBOUND, 1020ULL) == FWP_ACTION_BLOCK);
        FwpkclntGetStats(&Stats);
        CHECK(Stats.PacketsBlocked == 1ULL);

        CHECK(FwpkclntExpireConntrack(2000ULL, 500ULL) == 1U);
        FwpkclntGetConntrackStats(&CtStats);
        CHECK(CtStats.ActiveFlows == 0U && CtStats.ExpiredFlows == 1ULL);

        memset(&RuleV6, 0, sizeof(RuleV6));
        RuleV6.Action = FWP_ACTION_BLOCK;
        RuleV6.Direction = FWP_DIR_OUTBOUND;
        RuleV6.Protocol = 6U;
        RuleV6.DstPrefixLen = 48U;
        memcpy(RuleV6.DstIpv6, NetV6, 16U);
        RuleV6.DstPortMin = 8080U;
        RuleV6.DstPortMax = 8080U;
        RuleV6.Weight = 20ULL;
        CHECK(FwpkclntRegisterFilterV6(&RuleV6, &RuleId) == 1 && RuleId == 1U);
        FwpkclntGetConntrackStats(&CtStats);
        CHECK(CtStats.ActiveRulesV6 == 1U);
        Len = BuildIpv6TcpWithHopExt(Pkt, SrcV6, DstV6, 45000U, 8080U, 1);
        CHECK(FwpkclntClassifyIpv6(Pkt, Len, FWP_DIR_OUTBOUND) == FWP_ACTION_BLOCK);
        FwpkclntClearFiltersV6();
        FwpkclntGetConntrackStats(&CtStats);
        CHECK(CtStats.ActiveRulesV6 == 0U);
        CHECK(FwpkclntClassifyIpv6(Pkt, Len, FWP_DIR_OUTBOUND) == FWP_ACTION_PERMIT);
        FwpkclntClearFilters();
    }

    if (Failures)
    {
        fprintf(stderr, "t_fwpkclnt_stateful_v6: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
