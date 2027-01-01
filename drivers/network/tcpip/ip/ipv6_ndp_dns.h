/*
 * PROJECT:     LiberNT TCP/IP Protocol Driver (tcpip.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room IPv6 NDP (RFC 4861), DNS-over-HTTPS (RFC 8484), and mDNS (RFC 6762) wire codecs
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef LIBERNT_IPV6_NDP_DNS_H
#define LIBERNT_IPV6_NDP_DNS_H

#include <stdint.h>
#include <stddef.h>

#define ICMPV6_TYPE_ROUTER_SOLICIT   133U
#define ICMPV6_TYPE_ROUTER_ADVERT    134U
#define ICMPV6_TYPE_NEIGHBOR_SOLICIT 135U
#define ICMPV6_TYPE_NEIGHBOR_ADVERT  136U

#define NDP_OPT_SRC_LINK_ADDR        1U
#define NDP_OPT_TGT_LINK_ADDR        2U
#define NDP_OPT_PREFIX_INFO          3U

#define DNS_QTYPE_A                  1U
#define DNS_QTYPE_PTR                12U
#define DNS_QTYPE_AAAA               28U
#define DNS_QTYPE_SRV                33U
#define DNS_QCLASS_IN                1U
#define MDNS_QCLASS_QU_FLAG          0x8000U

typedef struct _NDP_PARSED_INFO
{
    uint8_t  Type;
    uint8_t  Flags;
    uint8_t  TargetAddr[16];
    int      HasLinkAddr;
    uint8_t  LinkAddr[6];
} NDP_PARSED_INFO;

typedef struct _DOH_HTTP_RESPONSE
{
    uint32_t HttpStatus;
    size_t   DnsPayloadLen;
} DOH_HTTP_RESPONSE;

uint16_t Ip6ComputeIcmpv6Checksum(const uint8_t SrcAddr[16],
                                  const uint8_t DstAddr[16],
                                  const uint8_t *IcmpPayload,
                                  size_t PayloadLen);

int Ip6ValidateNdpPacket(const uint8_t SrcAddr[16],
                         const uint8_t DstAddr[16],
                         uint8_t HopLimit,
                         const uint8_t *IcmpPayload,
                         size_t PayloadLen,
                         NDP_PARSED_INFO *InfoOut);

size_t DohBuildPostRequest(const char *Host,
                           const char *Path,
                           const uint8_t *DnsWire,
                           size_t DnsLen,
                           uint8_t *OutBuf,
                           size_t OutCap);

int DohParseHttpResponse(const uint8_t *RawResp,
                         size_t RawLen,
                         uint8_t *DnsOut,
                         size_t DnsCap,
                         DOH_HTTP_RESPONSE *MetaOut);

size_t MdnsEncodeQuery(const char *Hostname,
                       uint16_t QType,
                       int RequestUnicast,
                       uint8_t *OutBuf,
                       size_t OutCap);

int MdnsDecodeName(const uint8_t *Packet,
                   size_t PacketLen,
                   size_t Offset,
                   char *NameOut,
                   size_t NameCap,
                   size_t *NextOffsetOut);

#endif /* LIBERNT_IPV6_NDP_DNS_H */
