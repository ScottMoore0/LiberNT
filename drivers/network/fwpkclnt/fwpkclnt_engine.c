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
