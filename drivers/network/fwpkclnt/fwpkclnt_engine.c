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
            Table->Rules[i].Active = 1;
            Table->Rules[i].FilterId = Table->NextId++;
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
            return 1;
        }
    }
    return 0;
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
