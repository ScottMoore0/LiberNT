/*
 * PROJECT:     LiberNT WFP Kernel Client (fwpkclnt.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Stateful 5-tuple CIDR/port-range WFP filter classification engine
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _FWPKCLNT_ENGINE_H_
#define _FWPKCLNT_ENGINE_H_

#include <stdint.h>
#include <stddef.h>

#define FWP_MAX_FILTERS    64U
#define FWP_DIR_INBOUND    0U
#define FWP_DIR_OUTBOUND   1U

#define FWP_ACTION_PERMIT  1U
#define FWP_ACTION_BLOCK   2U

typedef struct _FWP_FILTER_RULE
{
    uint32_t Active;
    uint32_t FilterId;
    uint64_t Weight;
    uint32_t Action;
    uint8_t  Direction;
    uint8_t  Protocol;      /* 0 = any, 6 = TCP, 17 = UDP */
    uint8_t  SrcPrefixLen;  /* 0..32 */
    uint8_t  DstPrefixLen;  /* 0..32 */
    uint32_t SrcIpv4;       /* host byte order */
    uint32_t DstIpv4;
    uint16_t DstPortMin;
    uint16_t DstPortMax;
} FWP_FILTER_RULE;

typedef struct _FWP_PACKET_META
{
    uint8_t  Direction;
    uint8_t  Protocol;
    uint32_t SrcIpv4;
    uint32_t DstIpv4;
    uint16_t SrcPort;
    uint16_t DstPort;
} FWP_PACKET_META;

typedef struct _FWP_FILTER_TABLE
{
    uint32_t NextId;
    uint32_t DefaultAction;
    FWP_FILTER_RULE Rules[FWP_MAX_FILTERS];
} FWP_FILTER_TABLE;

void FwpTableInit(FWP_FILTER_TABLE *Table, uint32_t DefaultAction);
int FwpTableAddFilter(FWP_FILTER_TABLE *Table, const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut);
int FwpTableRemoveFilter(FWP_FILTER_TABLE *Table, uint32_t FilterId);
uint32_t FwpTableClassify(const FWP_FILTER_TABLE *Table, const FWP_PACKET_META *Pkt, uint32_t *MatchedIdOut);

int FwpParseIpv4Packet(const uint8_t *Packet, size_t Length, uint8_t Direction, FWP_PACKET_META *MetaOut);
uint32_t FwpEvaluateIpv4Packet(const FWP_FILTER_TABLE *Table, const uint8_t *Packet, size_t Length, uint8_t Direction);

extern FWP_FILTER_TABLE FwpkclntGlobalTable;

int FwpkclntRegisterFilter(const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut);
int FwpkclntRemoveFilter(uint32_t FilterId);
uint32_t FwpkclntClassifyIpv4(const uint8_t *Packet, size_t Length, uint8_t Direction);

#endif /* _FWPKCLNT_ENGINE_H_ */
