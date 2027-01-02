/*
 * PROJECT:     LiberNT WFP Kernel Client (fwpkclnt.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Stateful 5-tuple CIDR/port-range WFP filter classification engine
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "fwpkclnt_engine.h"

static uint32_t PrefixMask(uint8_t PrefixLen)
{
    if (PrefixLen == 0) return 0U;
    if (PrefixLen >= 32) return 0xFFFFFFFFU;
    return 0xFFFFFFFFU << (32U - PrefixLen);
}

static int AsciiEqNoCase(const char *A, const char *B)
{
    while (*A && *B)
    {
        char ca = (*A >= 'A' && *A <= 'Z') ? (char)(*A + 32) : *A;
        char cb = (*B >= 'A' && *B <= 'Z') ? (char)(*B + 32) : *B;
        if (ca != cb)
            return 0;
        A++;
        B++;
    }
    return (*A == '\0' && *B == '\0') ? 1 : 0;
}

void FwpTableInit(FWP_FILTER_TABLE *Table, uint32_t DefaultAction)
{
    memset(Table, 0, sizeof(*Table));
    Table->NextId = 1;
    Table->DefaultAction = (DefaultAction == FWP_ACTION_BLOCK) ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT;
}

int FwpTableAddFilter(FWP_FILTER_TABLE *Table, const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut)
{
    uint32_t i;
    if (!Table || !Rule || Rule->SrcPrefixLen > 32 || Rule->DstPrefixLen > 32)
        return 0;
    if (Rule->Action != FWP_ACTION_PERMIT && Rule->Action != FWP_ACTION_BLOCK)
        return 0;
    for (i = 0; i < FWP_MAX_FILTERS; ++i)
    {
        if (!Table->Rules[i].Active)
        {
            Table->Rules[i] = *Rule;
            Table->Rules[i].Name[FWP_RULE_NAME_MAX - 1U] = '\0';
            Table->Rules[i].Active = 1;
            Table->Rules[i].FilterId = Table->NextId++;
            Table->ActiveCount++;
            if (FilterIdOut) *FilterIdOut = Table->Rules[i].FilterId;
            return 1;
        }
    }
    return 0;
}

int FwpTableRemoveFilter(FWP_FILTER_TABLE *Table, uint32_t FilterId)
{
    uint32_t i;
    if (!Table || FilterId == 0) return 0;
    for (i = 0; i < FWP_MAX_FILTERS; ++i)
    {
        if (Table->Rules[i].Active && Table->Rules[i].FilterId == FilterId)
        {
            memset(&Table->Rules[i], 0, sizeof(Table->Rules[i]));
            if (Table->ActiveCount > 0U)
                Table->ActiveCount--;
            return 1;
        }
    }
    return 0;
}

int FwpTableRemoveFilterByName(FWP_FILTER_TABLE *Table, const char *Name)
{
    uint32_t i;
    int Removed = 0;
    if (!Table || !Name || !Name[0])
        return 0;
    for (i = 0; i < FWP_MAX_FILTERS; ++i)
    {
        if (Table->Rules[i].Active && AsciiEqNoCase(Table->Rules[i].Name, Name))
        {
            memset(&Table->Rules[i], 0, sizeof(Table->Rules[i]));
            if (Table->ActiveCount > 0U)
                Table->ActiveCount--;
            Removed++;
        }
    }
    return Removed;
}

void FwpTableClear(FWP_FILTER_TABLE *Table)
{
    uint32_t Def;
    if (!Table)
        return;
    Def = Table->DefaultAction ? Table->DefaultAction : FWP_ACTION_PERMIT;
    memset(Table->Rules, 0, sizeof(Table->Rules));
    Table->ActiveCount = 0U;
    Table->DefaultAction = Def;
    if (Table->NextId == 0U)
        Table->NextId = 1U;
}

uint32_t FwpTableClassify(const FWP_FILTER_TABLE *Table, const FWP_PACKET_META *Pkt, uint32_t *MatchedIdOut)
{
    uint32_t i, BestAction, BestId = 0;
    uint64_t BestWeight = 0;
    int HaveMatch = 0;

    if (!Table || !Pkt) return FWP_ACTION_BLOCK;
    BestAction = Table->DefaultAction;

    for (i = 0; i < FWP_MAX_FILTERS; ++i)
    {
        const FWP_FILTER_RULE *R = &Table->Rules[i];
        uint32_t SrcMask, DstMask;
        if (!R->Active || R->Direction != Pkt->Direction)
            continue;
        if (R->Protocol != 0 && R->Protocol != Pkt->Protocol)
            continue;
        SrcMask = PrefixMask(R->SrcPrefixLen);
        DstMask = PrefixMask(R->DstPrefixLen);
        if ((Pkt->SrcIpv4 & SrcMask) != (R->SrcIpv4 & SrcMask))
            continue;
        if ((Pkt->DstIpv4 & DstMask) != (R->DstIpv4 & DstMask))
            continue;
        if (R->DstPortMax != 0 && (Pkt->DstPort < R->DstPortMin || Pkt->DstPort > R->DstPortMax))
            continue;
        if (!HaveMatch || R->Weight > BestWeight)
        {
            HaveMatch = 1;
            BestWeight = R->Weight;
            BestAction = R->Action;
            BestId = R->FilterId;
        }
    }
    if (MatchedIdOut) *MatchedIdOut = BestId;
    return BestAction;
}

int FwpParseIpv4Packet(const uint8_t *Packet, size_t Length, uint8_t Direction, FWP_PACKET_META *MetaOut)
{
    uint8_t Version, Ihl;
    size_t HeaderBytes;

    if (!Packet || !MetaOut || Length < 20U)
        return 0;

    Version = (uint8_t)(Packet[0] >> 4);
    Ihl = (uint8_t)(Packet[0] & 0x0FU);
    HeaderBytes = (size_t)Ihl * 4U;
    if (Version != 4U || Ihl < 5U || HeaderBytes > Length)
        return 0;

    MetaOut->Direction = Direction;
    MetaOut->Protocol = Packet[9];
    MetaOut->SrcIpv4 = ((uint32_t)Packet[12] << 24) | ((uint32_t)Packet[13] << 16) |
                       ((uint32_t)Packet[14] << 8)  | (uint32_t)Packet[15];
    MetaOut->DstIpv4 = ((uint32_t)Packet[16] << 24) | ((uint32_t)Packet[17] << 16) |
                       ((uint32_t)Packet[18] << 8)  | (uint32_t)Packet[19];
    MetaOut->SrcPort = 0;
    MetaOut->DstPort = 0;

    if ((MetaOut->Protocol == 6U || MetaOut->Protocol == 17U) && HeaderBytes + 4U <= Length)
    {
        MetaOut->SrcPort = (uint16_t)(((uint16_t)Packet[HeaderBytes] << 8) | Packet[HeaderBytes + 1U]);
        MetaOut->DstPort = (uint16_t)(((uint16_t)Packet[HeaderBytes + 2U] << 8) | Packet[HeaderBytes + 3U]);
    }
    return 1;
}

uint32_t FwpEvaluateIpv4Packet(const FWP_FILTER_TABLE *Table, const uint8_t *Packet, size_t Length, uint8_t Direction)
{
    FWP_PACKET_META Meta;

    if (!Table)
        return FWP_ACTION_PERMIT;
    if (!FwpParseIpv4Packet(Packet, Length, Direction, &Meta))
        return FWP_ACTION_BLOCK;
    return FwpTableClassify(Table, &Meta, NULL);
}

FWP_CONNTRACK_TABLE FwpkclntGlobalConntrack = { 0U, { { 0 } } };
static uint64_t FwpkclntTrackedOutbound = 0ULL;
static uint64_t FwpkclntPermittedReturn = 0ULL;
static uint64_t FwpkclntExpiredFlows = 0ULL;

FWP_FILTER_TABLE FwpkclntGlobalTable = { 1U, FWP_ACTION_PERMIT, 0U, 0ULL, 0ULL, 0ULL, { { 0 } } };

int FwpkclntRegisterFilter(const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut)
{
    if (FwpkclntGlobalTable.NextId == 0U)
        FwpTableInit(&FwpkclntGlobalTable, FWP_ACTION_PERMIT);
    return FwpTableAddFilter(&FwpkclntGlobalTable, Rule, FilterIdOut);
}

int FwpkclntRemoveFilter(uint32_t FilterId)
{
    return FwpTableRemoveFilter(&FwpkclntGlobalTable, FilterId);
}

int FwpkclntRemoveFilterByName(const char *Name)
{
    return FwpTableRemoveFilterByName(&FwpkclntGlobalTable, Name);
}

void FwpkclntClearFilters(void)
{
    FwpTableClear(&FwpkclntGlobalTable);
    FwpConntrackInit(&FwpkclntGlobalConntrack);
    FwpkclntTrackedOutbound = 0ULL;
    FwpkclntPermittedReturn = 0ULL;
    FwpkclntExpiredFlows = 0ULL;
}

uint32_t FwpkclntClassifyIpv4(const uint8_t *Packet, size_t Length, uint8_t Direction)
{
    uint32_t Action;

    if (FwpkclntGlobalTable.NextId == 0U || FwpkclntGlobalTable.ActiveCount == 0U)
        return FWP_ACTION_PERMIT;
    Action = FwpEvaluateIpv4Packet(&FwpkclntGlobalTable, Packet, Length, Direction);
    FwpkclntGlobalTable.PacketsEvaluated++;
    if (Action == FWP_ACTION_BLOCK)
        FwpkclntGlobalTable.PacketsBlocked++;
    else
        FwpkclntGlobalTable.PacketsPermitted++;
    return Action;
}

void FwpkclntGetStats(FWP_FILTER_STATS *StatsOut)
{
    if (!StatsOut)
        return;
    StatsOut->ActiveRules = FwpkclntGlobalTable.ActiveCount;
    StatsOut->Reserved = 0U;
    StatsOut->PacketsEvaluated = FwpkclntGlobalTable.PacketsEvaluated;
    StatsOut->PacketsBlocked = FwpkclntGlobalTable.PacketsBlocked;
    StatsOut->PacketsPermitted = FwpkclntGlobalTable.PacketsPermitted;
}

FWP_FILTER_TABLE_V6 FwpkclntGlobalTableV6 = { 1U, FWP_ACTION_PERMIT, 0U, 0ULL, 0ULL, 0ULL, { { 0 } } };

static int PrefixMatchV6(const uint8_t Addr[16], const uint8_t Net[16], uint8_t PrefixLen)
{
    uint8_t FullBytes;
    uint8_t RemBits;
    uint8_t i;

    if (PrefixLen == 0U)
        return 1;
    if (PrefixLen > 128U)
        return 0;

    FullBytes = (uint8_t)(PrefixLen / 8U);
    RemBits = (uint8_t)(PrefixLen % 8U);
    for (i = 0; i < FullBytes; ++i)
    {
        if (Addr[i] != Net[i])
            return 0;
    }
    if (RemBits != 0U)
    {
        uint8_t Mask = (uint8_t)(0xFFU << (8U - RemBits));
        if ((Addr[FullBytes] & Mask) != (Net[FullBytes] & Mask))
            return 0;
    }
    return 1;
}

void FwpTableV6Init(FWP_FILTER_TABLE_V6 *Table, uint32_t DefaultAction)
{
    if (!Table)
        return;
    memset(Table, 0, sizeof(*Table));
    Table->NextId = 1U;
    Table->DefaultAction = (DefaultAction == FWP_ACTION_BLOCK) ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT;
}

int FwpTableV6AddFilter(FWP_FILTER_TABLE_V6 *Table, const FWP_FILTER_RULE_V6 *Rule, uint32_t *FilterIdOut)
{
    uint32_t i;

    if (!Table || !Rule || Rule->SrcPrefixLen > 128U || Rule->DstPrefixLen > 128U)
        return 0;
    if (Rule->Action != FWP_ACTION_PERMIT && Rule->Action != FWP_ACTION_BLOCK)
        return 0;
    if (Rule->SrcPortMax != 0U && Rule->SrcPortMin > Rule->SrcPortMax)
        return 0;
    if (Rule->DstPortMax != 0U && Rule->DstPortMin > Rule->DstPortMax)
        return 0;

    for (i = 0; i < FWP_MAX_FILTERS_V6; ++i)
    {
        if (!Table->Rules[i].Active)
        {
            Table->Rules[i] = *Rule;
            Table->Rules[i].Name[FWP_RULE_NAME_MAX - 1U] = '\0';
            Table->Rules[i].Active = 1U;
            Table->Rules[i].FilterId = Table->NextId++;
            Table->ActiveCount++;
            if (FilterIdOut)
                *FilterIdOut = Table->Rules[i].FilterId;
            return 1;
        }
    }
    return 0;
}

int FwpTableV6RemoveFilter(FWP_FILTER_TABLE_V6 *Table, uint32_t FilterId)
{
    uint32_t i;

    if (!Table || FilterId == 0U)
        return 0;
    for (i = 0; i < FWP_MAX_FILTERS_V6; ++i)
    {
        if (Table->Rules[i].Active && Table->Rules[i].FilterId == FilterId)
        {
            memset(&Table->Rules[i], 0, sizeof(Table->Rules[i]));
            if (Table->ActiveCount > 0U)
                Table->ActiveCount--;
            return 1;
        }
    }
    return 0;
}

uint32_t FwpTableV6Classify(const FWP_FILTER_TABLE_V6 *Table, const FWP_PACKET_META_V6 *Pkt, uint32_t *MatchedIdOut)
{
    uint32_t i;
    uint32_t BestAction;
    uint32_t BestId = 0U;
    uint64_t BestWeight = 0ULL;
    int HaveMatch = 0;

    if (!Table || !Pkt)
        return FWP_ACTION_BLOCK;
    BestAction = Table->DefaultAction;

    for (i = 0; i < FWP_MAX_FILTERS_V6; ++i)
    {
        const FWP_FILTER_RULE_V6 *R = &Table->Rules[i];
        if (!R->Active || R->Direction != Pkt->Direction)
            continue;
        if (R->Protocol != 0U && R->Protocol != Pkt->Protocol)
            continue;
        if (!PrefixMatchV6(Pkt->SrcIpv6, R->SrcIpv6, R->SrcPrefixLen))
            continue;
        if (!PrefixMatchV6(Pkt->DstIpv6, R->DstIpv6, R->DstPrefixLen))
            continue;
        if (R->SrcPortMax != 0U && (Pkt->SrcPort < R->SrcPortMin || Pkt->SrcPort > R->SrcPortMax))
            continue;
        if (R->DstPortMax != 0U && (Pkt->DstPort < R->DstPortMin || Pkt->DstPort > R->DstPortMax))
            continue;
        if (!HaveMatch || R->Weight > BestWeight)
        {
            HaveMatch = 1;
            BestWeight = R->Weight;
            BestAction = R->Action;
            BestId = R->FilterId;
        }
    }

    if (MatchedIdOut)
        *MatchedIdOut = BestId;
    return BestAction;
}

int FwpParseIpv6Packet(const uint8_t *Packet, size_t Length, uint8_t Direction, FWP_PACKET_META_V6 *MetaOut)
{
    uint8_t NextHdr;
    size_t Offset = 40U;
    uint32_t ExtCount = 0U;

    if (!Packet || !MetaOut || Length < 40U)
        return 0;
    if ((Packet[0] >> 4) != 6U)
        return 0;

    memset(MetaOut, 0, sizeof(*MetaOut));
    MetaOut->Direction = Direction;
    memcpy(MetaOut->SrcIpv6, Packet + 8U, 16U);
    memcpy(MetaOut->DstIpv6, Packet + 24U, 16U);
    NextHdr = Packet[6];

    /* Walk IPv6 extension headers (Hop-by-Hop=0, Routing=43, Fragment=44, DestOpts=60) */
    while (NextHdr == 0U || NextHdr == 43U || NextHdr == 44U || NextHdr == 60U)
    {
        size_t ExtLen;

        if (++ExtCount > 8U)
            return 0;
        if (NextHdr == 44U)
        {
            if (Length - Offset < 8U)
                return 0;
            NextHdr = Packet[Offset];
            Offset += 8U;
        }
        else
        {
            if (Length - Offset < 2U)
                return 0;
            ExtLen = ((size_t)Packet[Offset + 1U] + 1U) * 8U;
            if (Length - Offset < ExtLen)
                return 0;
            NextHdr = Packet[Offset];
            Offset += ExtLen;
        }
    }

    MetaOut->Protocol = NextHdr;
    if (NextHdr == 6U) /* TCP */
    {
        if (Length - Offset < 20U)
            return 0;
        MetaOut->SrcPort = (uint16_t)(((uint16_t)Packet[Offset] << 8) | Packet[Offset + 1U]);
        MetaOut->DstPort = (uint16_t)(((uint16_t)Packet[Offset + 2U] << 8) | Packet[Offset + 3U]);
        MetaOut->TcpFlags = Packet[Offset + 13U];
    }
    else if (NextHdr == 17U) /* UDP */
    {
        if (Length - Offset < 8U)
            return 0;
        MetaOut->SrcPort = (uint16_t)(((uint16_t)Packet[Offset] << 8) | Packet[Offset + 1U]);
        MetaOut->DstPort = (uint16_t)(((uint16_t)Packet[Offset + 2U] << 8) | Packet[Offset + 3U]);
    }

    return 1;
}

uint32_t FwpEvaluateIpv6Packet(const FWP_FILTER_TABLE_V6 *Table, const uint8_t *Packet, size_t Length, uint8_t Direction)
{
    FWP_PACKET_META_V6 Meta;

    if (!Table)
        return FWP_ACTION_BLOCK;
    if (!FwpParseIpv6Packet(Packet, Length, Direction, &Meta))
        return Table->DefaultAction;
    return FwpTableV6Classify(Table, &Meta, NULL);
}

uint32_t FwpkclntClassifyIpv6(const uint8_t *Packet, size_t Length, uint8_t Direction)
{
    uint32_t Action;

    FwpkclntGlobalTableV6.PacketsEvaluated++;
    Action = FwpEvaluateIpv6Packet(&FwpkclntGlobalTableV6, Packet, Length, Direction);
    if (Action == FWP_ACTION_BLOCK)
        FwpkclntGlobalTableV6.PacketsBlocked++;
    else
        FwpkclntGlobalTableV6.PacketsPermitted++;
    return Action;
}

void FwpConntrackInit(FWP_CONNTRACK_TABLE *Ct)
{
    if (!Ct)
        return;
    memset(Ct, 0, sizeof(*Ct));
}

static void StoreU32Addr(uint8_t Dst[16], uint32_t Addr)
{
    memset(Dst, 0, 16U);
    Dst[0] = (uint8_t)(Addr >> 24);
    Dst[1] = (uint8_t)((Addr >> 16) & 0xFFU);
    Dst[2] = (uint8_t)((Addr >> 8) & 0xFFU);
    Dst[3] = (uint8_t)(Addr & 0xFFU);
}

int FwpConntrackTrackOutboundV4(FWP_CONNTRACK_TABLE *Ct, const FWP_PACKET_META *Pkt, uint8_t TcpFlags, uint64_t NowTick)
{
    uint8_t Local[16];
    uint8_t Remote[16];
    uint32_t i;
    uint32_t FreeIdx = FWP_CONNTRACK_MAX;
    uint32_t OldestIdx = 0U;
    uint64_t OldestTick = UINT64_MAX;

    if (!Ct || !Pkt || (Pkt->Protocol != 6U && Pkt->Protocol != 17U))
        return 0;

    StoreU32Addr(Local, Pkt->SrcIpv4);
    StoreU32Addr(Remote, Pkt->DstIpv4);

    for (i = 0; i < FWP_CONNTRACK_MAX; ++i)
    {
        FWP_CONNTRACK_ENTRY *E = &Ct->Entries[i];
        if (!E->Active)
        {
            if (FreeIdx == FWP_CONNTRACK_MAX)
                FreeIdx = i;
            continue;
        }
        if (E->LastTick < OldestTick)
        {
            OldestTick = E->LastTick;
            OldestIdx = i;
        }
        if (!E->IsIpv6 && E->Protocol == Pkt->Protocol &&
            E->LocalPort == Pkt->SrcPort && E->RemotePort == Pkt->DstPort &&
            memcmp(E->LocalAddr, Local, 4U) == 0 && memcmp(E->RemoteAddr, Remote, 4U) == 0)
        {
            if (Pkt->Protocol == 6U && (TcpFlags & FWP_TCP_FLAG_RST))
            {
                memset(E, 0, sizeof(*E));
                if (Ct->ActiveCount > 0U)
                    Ct->ActiveCount--;
                return 1;
            }
            E->LastTick = NowTick;
            if (Pkt->Protocol == 6U && (TcpFlags & FWP_TCP_FLAG_FIN))
                E->State = 2U;
            return 1;
        }
    }

    if (Pkt->Protocol == 6U && (TcpFlags & FWP_TCP_FLAG_RST))
        return 1;

    if (FreeIdx == FWP_CONNTRACK_MAX)
    {
        FreeIdx = OldestIdx;
        if (Ct->ActiveCount > 0U)
            Ct->ActiveCount--;
    }

    memset(&Ct->Entries[FreeIdx], 0, sizeof(Ct->Entries[FreeIdx]));
    Ct->Entries[FreeIdx].Active = 1U;
    Ct->Entries[FreeIdx].IsIpv6 = 0U;
    Ct->Entries[FreeIdx].Protocol = Pkt->Protocol;
    Ct->Entries[FreeIdx].State = 1U;
    memcpy(Ct->Entries[FreeIdx].LocalAddr, Local, 4U);
    memcpy(Ct->Entries[FreeIdx].RemoteAddr, Remote, 4U);
    Ct->Entries[FreeIdx].LocalPort = Pkt->SrcPort;
    Ct->Entries[FreeIdx].RemotePort = Pkt->DstPort;
    Ct->Entries[FreeIdx].LastTick = NowTick;
    Ct->ActiveCount++;
    return 1;
}

int FwpConntrackMatchInboundV4(FWP_CONNTRACK_TABLE *Ct, const FWP_PACKET_META *Pkt, uint8_t TcpFlags, uint64_t NowTick)
{
    uint8_t Remote[16];
    uint8_t Local[16];
    uint32_t i;

    if (!Ct || !Pkt || (Pkt->Protocol != 6U && Pkt->Protocol != 17U))
        return 0;

    StoreU32Addr(Remote, Pkt->SrcIpv4);
    StoreU32Addr(Local, Pkt->DstIpv4);

    for (i = 0; i < FWP_CONNTRACK_MAX; ++i)
    {
        FWP_CONNTRACK_ENTRY *E = &Ct->Entries[i];
        if (!E->Active || E->IsIpv6 || E->Protocol != Pkt->Protocol)
            continue;
        if (E->LocalPort == Pkt->DstPort && E->RemotePort == Pkt->SrcPort &&
            memcmp(E->LocalAddr, Local, 4U) == 0 && memcmp(E->RemoteAddr, Remote, 4U) == 0)
        {
            if (Pkt->Protocol == 6U && (TcpFlags & FWP_TCP_FLAG_RST))
            {
                memset(E, 0, sizeof(*E));
                if (Ct->ActiveCount > 0U)
                    Ct->ActiveCount--;
            }
            else
            {
                E->LastTick = NowTick;
                if (Pkt->Protocol == 6U && (TcpFlags & FWP_TCP_FLAG_FIN))
                    E->State = 2U;
            }
            return 1;
        }
    }
    return 0;
}

uint32_t FwpConntrackExpire(FWP_CONNTRACK_TABLE *Ct, uint64_t NowTick, uint64_t TimeoutTicks)
{
    uint32_t i;
    uint32_t Expired = 0U;

    if (!Ct)
        return 0U;
    for (i = 0; i < FWP_CONNTRACK_MAX; ++i)
    {
        FWP_CONNTRACK_ENTRY *E = &Ct->Entries[i];
        if (E->Active && NowTick >= E->LastTick && (NowTick - E->LastTick) >= TimeoutTicks)
        {
            memset(E, 0, sizeof(*E));
            if (Ct->ActiveCount > 0U)
                Ct->ActiveCount--;
            Expired++;
        }
    }
    return Expired;
}

uint32_t FwpEvaluateIpv4Stateful(const FWP_FILTER_TABLE *Table, FWP_CONNTRACK_TABLE *Ct,
                                 const uint8_t *Packet, size_t Length, uint8_t Direction, uint64_t NowTick)
{
    FWP_PACKET_META Meta;
    uint8_t TcpFlags = 0U;
    uint32_t Action;
    uint32_t MatchedId = 0U;

    if (!Table)
        return FWP_ACTION_BLOCK;
    if (!FwpParseIpv4Packet(Packet, Length, Direction, &Meta))
        return Table->DefaultAction;

    if (Meta.Protocol == 6U)
    {
        size_t Ihl = (size_t)(Packet[0] & 0x0FU) * 4U;
        if (Length >= Ihl + 14U)
            TcpFlags = Packet[Ihl + 13U];
    }

    if (Direction == FWP_DIR_INBOUND && Ct != NULL)
    {
        /* Explicit inbound BLOCK rule still overrides conntrack; default BLOCK allows tracked return flows */
        Action = FwpTableClassify(Table, &Meta, &MatchedId);
        if (MatchedId != 0U)
            return Action;
        if (FwpConntrackMatchInboundV4(Ct, &Meta, TcpFlags, NowTick))
            return FWP_ACTION_PERMIT;
        return Action;
    }

    Action = FwpTableClassify(Table, &Meta, NULL);
    if (Direction == FWP_DIR_OUTBOUND && Action == FWP_ACTION_PERMIT && Ct != NULL)
        FwpConntrackTrackOutboundV4(Ct, &Meta, TcpFlags, NowTick);
    return Action;
}


int FwpkclntRegisterFilterV6(const FWP_FILTER_RULE_V6 *Rule, uint32_t *FilterIdOut)
{
    if (FwpkclntGlobalTableV6.NextId == 0U)
        FwpTableV6Init(&FwpkclntGlobalTableV6, FWP_ACTION_PERMIT);
    return FwpTableV6AddFilter(&FwpkclntGlobalTableV6, Rule, FilterIdOut);
}

void FwpkclntClearFiltersV6(void)
{
    FwpTableV6Init(&FwpkclntGlobalTableV6, FWP_ACTION_PERMIT);
}

uint32_t FwpkclntClassifyIpv4Stateful(const uint8_t *Packet, size_t Length, uint8_t Direction, uint64_t NowTick)
{
    FWP_PACKET_META Meta;
    uint8_t TcpFlags = 0U;
    uint32_t Action;
    uint32_t MatchedId = 0U;

    if (!Packet || Length < 20U)
        return FWP_ACTION_PERMIT;

    if (FwpkclntGlobalTable.NextId == 0U)
        FwpTableInit(&FwpkclntGlobalTable, FWP_ACTION_PERMIT);

    if (!FwpParseIpv4Packet(Packet, Length, Direction, &Meta))
        return FwpkclntGlobalTable.DefaultAction;

    if (Meta.Protocol == 6U)
    {
        size_t Ihl = (size_t)(Packet[0] & 0x0FU) * 4U;
        if (Length >= Ihl + 14U)
            TcpFlags = Packet[Ihl + 13U];
    }

    if (Direction == FWP_DIR_INBOUND)
    {
        Action = FwpTableClassify(&FwpkclntGlobalTable, &Meta, &MatchedId);
        if (MatchedId == 0U &&
            FwpConntrackMatchInboundV4(&FwpkclntGlobalConntrack, &Meta, TcpFlags, NowTick))
        {
            Action = FWP_ACTION_PERMIT;
            FwpkclntPermittedReturn++;
        }
    }
    else
    {
        Action = FwpTableClassify(&FwpkclntGlobalTable, &Meta, NULL);
        if (Direction == FWP_DIR_OUTBOUND && Action == FWP_ACTION_PERMIT)
        {
            if (FwpConntrackTrackOutboundV4(&FwpkclntGlobalConntrack, &Meta, TcpFlags, NowTick))
                FwpkclntTrackedOutbound++;
        }
    }

    FwpkclntGlobalTable.PacketsEvaluated++;
    if (Action == FWP_ACTION_BLOCK)
        FwpkclntGlobalTable.PacketsBlocked++;
    else
        FwpkclntGlobalTable.PacketsPermitted++;
    return Action;
}

uint32_t FwpkclntExpireConntrack(uint64_t NowTick, uint64_t TimeoutTicks)
{
    uint32_t Expired = FwpConntrackExpire(&FwpkclntGlobalConntrack, NowTick, TimeoutTicks);
    FwpkclntExpiredFlows += (uint64_t)Expired;
    return Expired;
}

void FwpkclntGetConntrackStats(FWP_CONNTRACK_STATS *StatsOut)
{
    if (!StatsOut)
        return;
    StatsOut->ActiveFlows = FwpkclntGlobalConntrack.ActiveCount;
    StatsOut->ActiveRulesV6 = FwpkclntGlobalTableV6.ActiveCount;
    StatsOut->TrackedOutbound = FwpkclntTrackedOutbound;
    StatsOut->PermittedReturn = FwpkclntPermittedReturn;
    StatsOut->ExpiredFlows = FwpkclntExpiredFlows;
}
