/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     IPv6 NDP validation, RFC 8484 DoH framing, and RFC 6762 mDNS codec tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "drivers/network/tcpip/ip/ipv6_ndp_dns.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

int main(void)
{
    const uint8_t LinkLocal[16] = { 0xFE,0x80,0,0,0,0,0,0,0,0,0,0,0,0,0,1 };
    const uint8_t UnicastDst[16] = { 0xFE,0x80,0,0,0,0,0,0,0,0,0,0,0,0,0,2 };
    const uint8_t AllNodesMcast[16] = { 0xFF,0x02,0,0,0,0,0,0,0,0,0,0,0,0,0,1 };
    uint8_t Ndp[32];
    uint16_t Csum;
    NDP_PARSED_INFO NdpInfo;
    uint8_t Wire[512];
    uint8_t DnsOut[128];
    DOH_HTTP_RESPONSE DohMeta;
    size_t Len, NextOff;
    char Name[128];

    /* 1. IPv6 NDP Neighbor Advertisement + Link-Layer option + checksum */
    memset(Ndp, 0, sizeof(Ndp));
    Ndp[0] = ICMPV6_TYPE_NEIGHBOR_ADVERT;
    Ndp[1] = 0U;
    Ndp[4] = 0x60U; /* Solicited + Override */
    memcpy(Ndp + 8U, LinkLocal, 16U);
    Ndp[24] = NDP_OPT_TGT_LINK_ADDR;
    Ndp[25] = 1U; /* 8 bytes */
    Ndp[26] = 0x52; Ndp[27] = 0x54; Ndp[28] = 0x00; Ndp[29] = 0x12; Ndp[30] = 0x34; Ndp[31] = 0x56;
    Csum = Ip6ComputeIcmpv6Checksum(LinkLocal, UnicastDst, Ndp, sizeof(Ndp));
    Ndp[2] = (uint8_t)(Csum >> 8);
    Ndp[3] = (uint8_t)(Csum & 0xFFU);

    CHECK(Ip6ValidateNdpPacket(LinkLocal, UnicastDst, 255U, Ndp, sizeof(Ndp), &NdpInfo) == 1);
    CHECK(NdpInfo.Type == ICMPV6_TYPE_NEIGHBOR_ADVERT && NdpInfo.HasLinkAddr == 1);
    CHECK(NdpInfo.LinkAddr[0] == 0x52U && NdpInfo.LinkAddr[5] == 0x56U);

    /* RFC 4861 security guards: HopLimit != 255 must fail; Solicited NA to multicast must fail; zero option len must fail */
    CHECK(Ip6ValidateNdpPacket(LinkLocal, UnicastDst, 64U, Ndp, sizeof(Ndp), &NdpInfo) == 0);
    Ndp[2] = 0U; Ndp[3] = 0U;
    Csum = Ip6ComputeIcmpv6Checksum(LinkLocal, AllNodesMcast, Ndp, sizeof(Ndp));
    Ndp[2] = (uint8_t)(Csum >> 8); Ndp[3] = (uint8_t)(Csum & 0xFFU);
    CHECK(Ip6ValidateNdpPacket(LinkLocal, AllNodesMcast, 255U, Ndp, sizeof(Ndp), &NdpInfo) == 0);

    /* Zero option length (infinite loop hazard) rejected */
    Ndp[25] = 0U;
    Ndp[2] = 0U; Ndp[3] = 0U;
    Csum = Ip6ComputeIcmpv6Checksum(LinkLocal, UnicastDst, Ndp, sizeof(Ndp));
    Ndp[2] = (uint8_t)(Csum >> 8); Ndp[3] = (uint8_t)(Csum & 0xFFU);
    CHECK(Ip6ValidateNdpPacket(LinkLocal, UnicastDst, 255U, Ndp, sizeof(Ndp), &NdpInfo) == 0);

    /* 2. mDNS .local query encoding & compressed name decoding + loop guard */
    Len = MdnsEncodeQuery("printer.local", DNS_QTYPE_AAAA, 1, Wire, sizeof(Wire));
    CHECK(Len > 20U);
    CHECK(Wire[0] == 0U && Wire[1] == 0U && Wire[5] == 1U); /* ID=0, QDCOUNT=1 */
    CHECK(MdnsDecodeName(Wire, Len, 12U, Name, sizeof(Name), &NextOff) == 1);
    CHECK(strcmp(Name, "printer.local") == 0);
    CHECK(((uint16_t)Wire[NextOff] << 8 | Wire[NextOff + 1U]) == DNS_QTYPE_AAAA);
    CHECK(((uint16_t)Wire[NextOff + 2U] << 8 | Wire[NextOff + 3U]) == (DNS_QCLASS_IN | MDNS_QCLASS_QU_FLAG));

    /* Reject malformed empty label and compression-pointer self-loop */
    CHECK(MdnsEncodeQuery("bad..local", DNS_QTYPE_A, 0, Wire, sizeof(Wire)) == 0U);
    {
        uint8_t LoopPkt[16] = { 0 };
        LoopPkt[12] = 0xC0U;
        LoopPkt[13] = 12U; /* Points to itself */
        CHECK(MdnsDecodeName(LoopPkt, sizeof(LoopPkt), 12U, Name, sizeof(Name), &NextOff) == 0);
        LoopPkt[12] = 0xC0U; LoopPkt[13] = 14U;
        LoopPkt[14] = 0xC0U; LoopPkt[15] = 12U; /* 2-node cycle */
        CHECK(MdnsDecodeName(LoopPkt, sizeof(LoopPkt), 12U, Name, sizeof(Name), &NextOff) == 0);
    }

    /* 3. RFC 8484 DNS-over-HTTPS POST request & response parsing */
    {
        uint8_t DnsQuery[32];
        size_t QLen = MdnsEncodeQuery("example.com", DNS_QTYPE_AAAA, 0, DnsQuery, sizeof(DnsQuery));
        size_t ReqLen;
        uint8_t HttpResp[256];
        const char *HdrOk = "HTTP/1.1 200 OK\r\nContent-Type: application/dns-message\r\nContent-Length: 29\r\n\r\n";
        const char *HdrWrongType = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 29\r\n\r\n";

        CHECK(QLen == 29U);
        /* Reject header injection via CR/LF */
        CHECK(DohBuildPostRequest("dns.google\r\nEvil: 1", "/dns-query", DnsQuery, QLen, Wire, sizeof(Wire)) == 0U);
        ReqLen = DohBuildPostRequest("dns.google", "/dns-query", DnsQuery, QLen, Wire, sizeof(Wire));
        CHECK(ReqLen > QLen + 60U);
        CHECK(memcmp(Wire, "POST /dns-query HTTP/1.1\r\n", 26U) == 0);
        CHECK(memcmp(Wire + ReqLen - QLen, DnsQuery, QLen) == 0);

        memcpy(HttpResp, HdrOk, strlen(HdrOk));
        memcpy(HttpResp + strlen(HdrOk), DnsQuery, QLen);
        CHECK(DohParseHttpResponse(HttpResp, strlen(HdrOk) + QLen, DnsOut, sizeof(DnsOut), &DohMeta) == 1);
        CHECK(DohMeta.HttpStatus == 200U && DohMeta.DnsPayloadLen == QLen);
        CHECK(memcmp(DnsOut, DnsQuery, QLen) == 0);

        /* Truncated body fails */
        CHECK(DohParseHttpResponse(HttpResp, strlen(HdrOk) + QLen - 1U, DnsOut, sizeof(DnsOut), &DohMeta) == 0);
        /* Wrong Content-Type fails */
        memcpy(HttpResp, HdrWrongType, strlen(HdrWrongType));
        memcpy(HttpResp + strlen(HdrWrongType), DnsQuery, QLen);
        CHECK(DohParseHttpResponse(HttpResp, strlen(HdrWrongType) + QLen, DnsOut, sizeof(DnsOut), &DohMeta) == 0);
    }

    if (Failures)
    {
        fprintf(stderr, "t_ipv6_ndp_doh_mdns: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
