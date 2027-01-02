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
#define FWP_RULE_NAME_MAX  64U
#define FWP_DIR_INBOUND    0U
#define FWP_DIR_OUTBOUND   1U

#define FWP_ACTION_PERMIT  1U
#define FWP_ACTION_BLOCK   2U

/* Buffered IOCTLs exposed via tcpip/fwpkclnt control device (FILE_DEVICE_NETWORK = 0x12) */
#define IOCTL_FWPKCLNT_ADD_RULE       0x001223C0U
#define IOCTL_FWPKCLNT_DEL_RULE_NAME  0x001223C4U
#define IOCTL_FWPKCLNT_CLEAR_RULES    0x001223C8U
#define IOCTL_FWPKCLNT_GET_STATS      0x001223CCU

typedef struct _FWP_FILTER_RULE
{
    uint32_t Active;
    uint32_t FilterId;
    uint64_t Weight;
    uint32_t Action;
    uint8_t  Direction;
    uint8_t  Protocol;      /* 0 = any, 1 = ICMP, 6 = TCP, 17 = UDP */
    uint8_t  SrcPrefixLen;  /* 0..32 */
    uint8_t  DstPrefixLen;  /* 0..32 */
    uint32_t SrcIpv4;       /* host byte order */
    uint32_t DstIpv4;
    uint16_t DstPortMin;
    uint16_t DstPortMax;
    char     Name[FWP_RULE_NAME_MAX];
} FWP_FILTER_RULE;

typedef struct _FWP_FILTER_STATS
{
    uint32_t ActiveRules;
    uint32_t Reserved;
    uint64_t PacketsEvaluated;
    uint64_t PacketsBlocked;
    uint64_t PacketsPermitted;
} FWP_FILTER_STATS;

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
    uint32_t ActiveCount;
    uint64_t PacketsEvaluated;
    uint64_t PacketsBlocked;
    uint64_t PacketsPermitted;
    FWP_FILTER_RULE Rules[FWP_MAX_FILTERS];
} FWP_FILTER_TABLE;

void FwpTableInit(FWP_FILTER_TABLE *Table, uint32_t DefaultAction);
int FwpTableAddFilter(FWP_FILTER_TABLE *Table, const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut);
int FwpTableRemoveFilter(FWP_FILTER_TABLE *Table, uint32_t FilterId);
int FwpTableRemoveFilterByName(FWP_FILTER_TABLE *Table, const char *Name);
void FwpTableClear(FWP_FILTER_TABLE *Table);
uint32_t FwpTableClassify(const FWP_FILTER_TABLE *Table, const FWP_PACKET_META *Pkt, uint32_t *MatchedIdOut);

int FwpParseIpv4Packet(const uint8_t *Packet, size_t Length, uint8_t Direction, FWP_PACKET_META *MetaOut);
uint32_t FwpEvaluateIpv4Packet(const FWP_FILTER_TABLE *Table, const uint8_t *Packet, size_t Length, uint8_t Direction);

extern FWP_FILTER_TABLE FwpkclntGlobalTable;

int FwpkclntRegisterFilter(const FWP_FILTER_RULE *Rule, uint32_t *FilterIdOut);
int FwpkclntRemoveFilter(uint32_t FilterId);
int FwpkclntRemoveFilterByName(const char *Name);
void FwpkclntClearFilters(void);
uint32_t FwpkclntClassifyIpv4(const uint8_t *Packet, size_t Length, uint8_t Direction);
void FwpkclntGetStats(FWP_FILTER_STATS *StatsOut);


/* Stateful connection tracking and IPv6 WFP filter extensions */
#define FWP_MAX_FILTERS_V6      64U
#define FWP_CONNTRACK_MAX       128U
#define FWP_TCP_FLAG_FIN        0x01U
#define FWP_TCP_FLAG_SYN        0x02U
#define FWP_TCP_FLAG_RST        0x04U
#define FWP_TCP_FLAG_ACK        0x10U

typedef struct _FWP_FILTER_RULE_V6
{
    uint32_t Active;
    uint32_t FilterId;
    uint64_t Weight;
    uint32_t Action;
    uint8_t  Direction;
    uint8_t  Protocol;      /* 0 = any, 6 = TCP, 17 = UDP, 58 = ICMPv6 */
    uint8_t  SrcPrefixLen;  /* 0..128 */
    uint8_t  DstPrefixLen;  /* 0..128 */
    uint8_t  SrcIpv6[16];
    uint8_t  DstIpv6[16];
    uint16_t SrcPortMin;
    uint16_t SrcPortMax;
    uint16_t DstPortMin;
    uint16_t DstPortMax;
    char     Name[FWP_RULE_NAME_MAX];
} FWP_FILTER_RULE_V6;

typedef struct _FWP_PACKET_META_V6
{
    uint8_t  Direction;
    uint8_t  Protocol;
    uint8_t  SrcIpv6[16];
    uint8_t  DstIpv6[16];
    uint16_t SrcPort;
    uint16_t DstPort;
    uint8_t  TcpFlags;
} FWP_PACKET_META_V6;

typedef struct _FWP_FILTER_TABLE_V6
{
    uint32_t NextId;
    uint32_t DefaultAction;
    uint32_t ActiveCount;
    uint64_t PacketsEvaluated;
    uint64_t PacketsBlocked;
    uint64_t PacketsPermitted;
    FWP_FILTER_RULE_V6 Rules[FWP_MAX_FILTERS_V6];
} FWP_FILTER_TABLE_V6;

typedef struct _FWP_CONNTRACK_ENTRY
{
    uint32_t Active;
    uint8_t  IsIpv6;
    uint8_t  Protocol;
    uint8_t  State;         /* 1 = established/open, 2 = closing */
    uint8_t  Reserved;
    uint8_t  LocalAddr[16];
    uint8_t  RemoteAddr[16];
    uint16_t LocalPort;
    uint16_t RemotePort;
    uint64_t LastTick;
} FWP_CONNTRACK_ENTRY;

typedef struct _FWP_CONNTRACK_TABLE
{
    uint32_t ActiveCount;
    FWP_CONNTRACK_ENTRY Entries[FWP_CONNTRACK_MAX];
} FWP_CONNTRACK_TABLE;

void FwpTableV6Init(FWP_FILTER_TABLE_V6 *Table, uint32_t DefaultAction);
int FwpTableV6AddFilter(FWP_FILTER_TABLE_V6 *Table, const FWP_FILTER_RULE_V6 *Rule, uint32_t *FilterIdOut);
int FwpTableV6RemoveFilter(FWP_FILTER_TABLE_V6 *Table, uint32_t FilterId);
uint32_t FwpTableV6Classify(const FWP_FILTER_TABLE_V6 *Table, const FWP_PACKET_META_V6 *Pkt, uint32_t *MatchedIdOut);
int FwpParseIpv6Packet(const uint8_t *Packet, size_t Length, uint8_t Direction, FWP_PACKET_META_V6 *MetaOut);
uint32_t FwpEvaluateIpv6Packet(const FWP_FILTER_TABLE_V6 *Table, const uint8_t *Packet, size_t Length, uint8_t Direction);

void FwpConntrackInit(FWP_CONNTRACK_TABLE *Ct);
int FwpConntrackTrackOutboundV4(FWP_CONNTRACK_TABLE *Ct, const FWP_PACKET_META *Pkt, uint8_t TcpFlags, uint64_t NowTick);
int FwpConntrackMatchInboundV4(FWP_CONNTRACK_TABLE *Ct, const FWP_PACKET_META *Pkt, uint8_t TcpFlags, uint64_t NowTick);
uint32_t FwpConntrackExpire(FWP_CONNTRACK_TABLE *Ct, uint64_t NowTick, uint64_t TimeoutTicks);
uint32_t FwpEvaluateIpv4Stateful(const FWP_FILTER_TABLE *Table, FWP_CONNTRACK_TABLE *Ct,
                                 const uint8_t *Packet, size_t Length, uint8_t Direction, uint64_t NowTick);

extern FWP_FILTER_TABLE_V6 FwpkclntGlobalTableV6;
uint32_t FwpkclntClassifyIpv6(const uint8_t *Packet, size_t Length, uint8_t Direction);


#define IOCTL_FWPKCLNT_ADD_RULE_V6          0x001223D0U
#define IOCTL_FWPKCLNT_CLEAR_RULES_V6       0x001223D4U
#define IOCTL_FWPKCLNT_GET_CONNTRACK_STATS  0x001223D8U
#define IOCTL_FWPKCLNT_EXPIRE_CONNTRACK     0x001223DCU

typedef struct _FWP_CONNTRACK_STATS
{
    uint32_t ActiveFlows;
    uint32_t ActiveRulesV6;
    uint64_t TrackedOutbound;
    uint64_t PermittedReturn;
    uint64_t ExpiredFlows;
} FWP_CONNTRACK_STATS;

extern FWP_CONNTRACK_TABLE FwpkclntGlobalConntrack;
int FwpkclntRegisterFilterV6(const FWP_FILTER_RULE_V6 *Rule, uint32_t *FilterIdOut);
void FwpkclntClearFiltersV6(void);
uint32_t FwpkclntClassifyIpv4Stateful(const uint8_t *Packet, size_t Length, uint8_t Direction, uint64_t NowTick);
uint32_t FwpkclntExpireConntrack(uint64_t NowTick, uint64_t TimeoutTicks);
void FwpkclntGetConntrackStats(FWP_CONNTRACK_STATS *StatsOut);

#endif /* _FWPKCLNT_ENGINE_H_ */
