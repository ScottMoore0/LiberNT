/*
 * PROJECT:     LiberNT TCP/IP Protocol Driver (tcpip.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room IPv6 NDP (RFC 4861), DNS-over-HTTPS (RFC 8484), and mDNS (RFC 6762) wire codecs
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "ipv6_ndp_dns.h"

static uint32_t SumBytes(const uint8_t *Data, size_t Len)
{
    uint32_t Sum = 0U;
    size_t i = 0U;

    while (i + 1U < Len)
    {
        Sum += ((uint32_t)Data[i] << 8) | (uint32_t)Data[i + 1U];
        i += 2U;
    }
    if (i < Len)
        Sum += (uint32_t)Data[i] << 8;
    return Sum;
}

uint16_t Ip6ComputeIcmpv6Checksum(const uint8_t SrcAddr[16],
                                  const uint8_t DstAddr[16],
                                  const uint8_t *IcmpPayload,
                                  size_t PayloadLen)
{
    uint32_t Sum = 0U;
    uint8_t Pseudo[8];

    if (!SrcAddr || !DstAddr || !IcmpPayload || PayloadLen < 4U || PayloadLen > 0xFFFFU)
        return 0U;

    Sum += SumBytes(SrcAddr, 16U);
    Sum += SumBytes(DstAddr, 16U);

    Pseudo[0] = 0U;
    Pseudo[1] = 0U;
    Pseudo[2] = (uint8_t)((PayloadLen >> 8) & 0xFFU);
    Pseudo[3] = (uint8_t)(PayloadLen & 0xFFU);
    Pseudo[4] = 0U;
    Pseudo[5] = 0U;
    Pseudo[6] = 0U;
    Pseudo[7] = 58U; /* IPPROTO_ICMPV6 */
    Sum += SumBytes(Pseudo, sizeof(Pseudo));
    Sum += SumBytes(IcmpPayload, PayloadLen);

    while (Sum >> 16)
        Sum = (Sum & 0xFFFFU) + (Sum >> 16);

    return (uint16_t)(~Sum & 0xFFFFU);
}

int Ip6ValidateNdpPacket(const uint8_t SrcAddr[16],
                         const uint8_t DstAddr[16],
                         uint8_t HopLimit,
                         const uint8_t *IcmpPayload,
                         size_t PayloadLen,
                         NDP_PARSED_INFO *InfoOut)
{
    uint8_t Type;
    uint8_t Code;
    size_t OptPos;
    uint8_t ExpectedOpt;

    if (!SrcAddr || !DstAddr || !IcmpPayload || !InfoOut || PayloadLen < 8U)
        return 0;

    /* RFC 4861: NDP packets MUST have Hop Limit 255 and ICMP Code 0 */
    if (HopLimit != 255U)
        return 0;
    Type = IcmpPayload[0];
    Code = IcmpPayload[1];
    if (Code != 0U)
        return 0;

    /* Verify ICMPv6 checksum over full packet (valid packet sums to 0) */
    if (Ip6ComputeIcmpv6Checksum(SrcAddr, DstAddr, IcmpPayload, PayloadLen) != 0U)
        return 0;

    memset(InfoOut, 0, sizeof(*InfoOut));
    InfoOut->Type = Type;

    if (Type == ICMPV6_TYPE_NEIGHBOR_SOLICIT)
    {
        if (PayloadLen < 24U)
            return 0;
        /* Target address must not be multicast (ff00::/8) */
        if (IcmpPayload[8] == 0xFFU)
            return 0;
        memcpy(InfoOut->TargetAddr, IcmpPayload + 8U, 16U);
        OptPos = 24U;
        ExpectedOpt = NDP_OPT_SRC_LINK_ADDR;
    }
    else if (Type == ICMPV6_TYPE_NEIGHBOR_ADVERT)
    {
        if (PayloadLen < 24U)
            return 0;
        if (IcmpPayload[8] == 0xFFU)
            return 0;
        InfoOut->Flags = IcmpPayload[4];
        /* RFC 4861 7.1.2: If IP Destination is multicast, Solicited flag (0x40) MUST be zero */
        if (DstAddr[0] == 0xFFU && (InfoOut->Flags & 0x40U) != 0U)
            return 0;
        memcpy(InfoOut->TargetAddr, IcmpPayload + 8U, 16U);
        OptPos = 24U;
        ExpectedOpt = NDP_OPT_TGT_LINK_ADDR;
    }
    else if (Type == ICMPV6_TYPE_ROUTER_ADVERT)
    {
        if (PayloadLen < 16U)
            return 0;
        /* RFC 4861 6.1.2: Router Advertisement source must be link-local (fe80::/10) */
        if (SrcAddr[0] != 0xFEU || (SrcAddr[1] & 0xC0U) != 0x80U)
            return 0;
        InfoOut->Flags = IcmpPayload[5];
        OptPos = 16U;
        ExpectedOpt = NDP_OPT_SRC_LINK_ADDR;
    }
    else
    {
        return 0;
    }

    /* Validate all NDP options (Length is in units of 8 octets and MUST be > 0) */
    while (OptPos < PayloadLen)
    {
        uint8_t OptType;
        uint8_t OptUnits;
        size_t OptBytes;

        if (PayloadLen - OptPos < 2U)
            return 0;
        OptType = IcmpPayload[OptPos];
        OptUnits = IcmpPayload[OptPos + 1U];
        if (OptUnits == 0U)
            return 0;
        OptBytes = (size_t)OptUnits * 8U;
        if (PayloadLen - OptPos < OptBytes)
            return 0;

        if (OptType == ExpectedOpt && OptBytes >= 8U && !InfoOut->HasLinkAddr)
        {
            memcpy(InfoOut->LinkAddr, IcmpPayload + OptPos + 2U, 6U);
            InfoOut->HasLinkAddr = 1;
        }
        OptPos += OptBytes;
    }

    return 1;
}

static size_t AppendStr(uint8_t *Buf, size_t Cap, size_t Pos, const char *Str)
{
    size_t Len = strlen(Str);
    if (Pos > Cap || Cap - Pos < Len)
        return 0U;
    memcpy(Buf + Pos, Str, Len);
    return Pos + Len;
}

static size_t AppendUint(uint8_t *Buf, size_t Cap, size_t Pos, size_t Val)
{
    char Digits[24];
    size_t n = 0U;

    if (Val == 0U)
    {
        Digits[n++] = '0';
    }
    else
    {
        while (Val > 0U && n < sizeof(Digits))
        {
            Digits[n++] = (char)('0' + (Val % 10U));
            Val /= 10U;
        }
    }
    if (Pos > Cap || Cap - Pos < n)
        return 0U;
    while (n > 0U)
        Buf[Pos++] = (uint8_t)Digits[--n];
    return Pos;
}

static int HasCrLf(const char *Str)
{
    while (*Str)
    {
        if (*Str == '\r' || *Str == '\n')
            return 1;
        Str++;
    }
    return 0;
}

size_t DohBuildPostRequest(const char *Host,
                           const char *Path,
                           const uint8_t *DnsWire,
                           size_t DnsLen,
                           uint8_t *OutBuf,
                           size_t OutCap)
{
    size_t Pos = 0U;

    if (!Host || !Host[0] || !Path || Path[0] != '/' || !DnsWire || DnsLen < 12U || DnsLen > 65535U || !OutBuf)
        return 0U;
    if (HasCrLf(Host) || HasCrLf(Path))
        return 0U;

    Pos = AppendStr(OutBuf, OutCap, Pos, "POST ");
    if (!Pos) return 0U;
    Pos = AppendStr(OutBuf, OutCap, Pos, Path);
    if (!Pos) return 0U;
    Pos = AppendStr(OutBuf, OutCap, Pos, " HTTP/1.1\r\nHost: ");
    if (!Pos) return 0U;
    Pos = AppendStr(OutBuf, OutCap, Pos, Host);
    if (!Pos) return 0U;
    Pos = AppendStr(OutBuf, OutCap, Pos,
                    "\r\nContent-Type: application/dns-message\r\n"
                    "Accept: application/dns-message\r\n"
                    "Content-Length: ");
    if (!Pos) return 0U;
    Pos = AppendUint(OutBuf, OutCap, Pos, DnsLen);
    if (!Pos) return 0U;
    Pos = AppendStr(OutBuf, OutCap, Pos, "\r\nConnection: close\r\n\r\n");
    if (!Pos || OutCap - Pos < DnsLen)
        return 0U;

    memcpy(OutBuf + Pos, DnsWire, DnsLen);
    return Pos + DnsLen;
}

static int AsciiStartsWithNoCase(const uint8_t *Data, size_t Len, const char *Prefix)
{
    size_t PLen = strlen(Prefix);
    size_t i;

    if (Len < PLen)
        return 0;
    for (i = 0; i < PLen; ++i)
    {
        uint8_t a = Data[i];
        uint8_t b = (uint8_t)Prefix[i];
        if (a >= 'A' && a <= 'Z') a = (uint8_t)(a + 32U);
        if (b >= 'A' && b <= 'Z') b = (uint8_t)(b + 32U);
        if (a != b)
            return 0;
    }
    return 1;
}

int DohParseHttpResponse(const uint8_t *RawResp,
                         size_t RawLen,
                         uint8_t *DnsOut,
                         size_t DnsCap,
                         DOH_HTTP_RESPONSE *MetaOut)
{
    size_t HdrEnd = 0U;
    size_t i;
    uint32_t Status = 0U;
    size_t ContentLen = 0U;
    int HaveLen = 0;
    int ValidMediaType = 0;
    size_t LineStart;

    if (!RawResp || !DnsOut || !MetaOut || RawLen < 20U)
        return 0;

    for (i = 0; i + 3U < RawLen; ++i)
    {
        if (RawResp[i] == '\r' && RawResp[i + 1U] == '\n' &&
            RawResp[i + 2U] == '\r' && RawResp[i + 3U] == '\n')
        {
            HdrEnd = i + 4U;
            break;
        }
    }
    if (HdrEnd == 0U || !AsciiStartsWithNoCase(RawResp, HdrEnd, "HTTP/1."))
        return 0;

    /* Parse status code after first space */
    i = 0U;
    while (i < HdrEnd && RawResp[i] != ' ' && RawResp[i] != '\r')
        i++;
    if (i + 4U > HdrEnd || RawResp[i] != ' ')
        return 0;
    i++;
    if (RawResp[i] < '0' || RawResp[i] > '9' ||
        RawResp[i + 1U] < '0' || RawResp[i + 1U] > '9' ||
        RawResp[i + 2U] < '0' || RawResp[i + 2U] > '9')
        return 0;
    Status = (uint32_t)(RawResp[i] - '0') * 100U +
             (uint32_t)(RawResp[i + 1U] - '0') * 10U +
             (uint32_t)(RawResp[i + 2U] - '0');

    MetaOut->HttpStatus = Status;
    MetaOut->DnsPayloadLen = 0U;
    if (Status != 200U)
        return 0;

    /* Walk headers */
    LineStart = 0U;
    while (LineStart < HdrEnd && RawResp[LineStart] != '\n')
        LineStart++;
    if (LineStart < HdrEnd)
        LineStart++;

    while (LineStart + 2U < HdrEnd)
    {
        size_t LineEnd = LineStart;
        size_t LineLen;
        while (LineEnd < HdrEnd && RawResp[LineEnd] != '\r')
            LineEnd++;
        LineLen = LineEnd - LineStart;

        if (AsciiStartsWithNoCase(RawResp + LineStart, LineLen, "content-type:"))
        {
            size_t p = LineStart + 13U;
            while (p < LineEnd && (RawResp[p] == ' ' || RawResp[p] == '\t'))
                p++;
            if (AsciiStartsWithNoCase(RawResp + p, LineEnd - p, "application/dns-message"))
                ValidMediaType = 1;
        }
        else if (AsciiStartsWithNoCase(RawResp + LineStart, LineLen, "content-length:"))
        {
            size_t p = LineStart + 15U;
            size_t v = 0U;
            int Digits = 0;
            while (p < LineEnd && (RawResp[p] == ' ' || RawResp[p] == '\t'))
                p++;
            while (p < LineEnd && RawResp[p] >= '0' && RawResp[p] <= '9')
            {
                if (v > 65535U)
                    return 0;
                v = v * 10U + (size_t)(RawResp[p] - '0');
                Digits = 1;
                p++;
            }
            if (!Digits)
                return 0;
            ContentLen = v;
            HaveLen = 1;
        }

        LineStart = (LineEnd + 2U <= HdrEnd) ? (LineEnd + 2U) : HdrEnd;
    }

    if (!ValidMediaType || !HaveLen || ContentLen < 12U)
        return 0;
    if (RawLen - HdrEnd < ContentLen || DnsCap < ContentLen)
        return 0;

    memcpy(DnsOut, RawResp + HdrEnd, ContentLen);
    MetaOut->DnsPayloadLen = ContentLen;
    return 1;
}

size_t MdnsEncodeQuery(const char *Hostname,
                       uint16_t QType,
                       int RequestUnicast,
                       uint8_t *OutBuf,
                       size_t OutCap)
{
    size_t Pos = 12U;
    const char *P;
    uint16_t QClass = (uint16_t)(DNS_QCLASS_IN | (RequestUnicast ? MDNS_QCLASS_QU_FLAG : 0U));

    if (!Hostname || !Hostname[0] || !OutBuf || OutCap < 18U)
        return 0U;

    memset(OutBuf, 0, 12U);
    /* RFC 6762: Query ID = 0, Flags = 0, QDCOUNT = 1 */
    OutBuf[4] = 0U;
    OutBuf[5] = 1U;

    P = Hostname;
    while (*P)
    {
        const char *Dot = P;
        size_t LabelLen;

        while (*Dot && *Dot != '.')
            Dot++;
        LabelLen = (size_t)(Dot - P);
        if (LabelLen == 0U || LabelLen > 63U)
            return 0U;
        if (Pos + 1U + LabelLen + 1U + 4U > OutCap || (Pos - 12U) + 1U + LabelLen > 254U)
            return 0U;

        OutBuf[Pos++] = (uint8_t)LabelLen;
        memcpy(OutBuf + Pos, P, LabelLen);
        Pos += LabelLen;

        P = Dot;
        if (*P == '.')
            P++;
    }

    if (Pos + 5U > OutCap)
        return 0U;
    OutBuf[Pos++] = 0U; /* Root label */
    OutBuf[Pos++] = (uint8_t)(QType >> 8);
    OutBuf[Pos++] = (uint8_t)(QType & 0xFFU);
    OutBuf[Pos++] = (uint8_t)(QClass >> 8);
    OutBuf[Pos++] = (uint8_t)(QClass & 0xFFU);
    return Pos;
}

int MdnsDecodeName(const uint8_t *Packet,
                   size_t PacketLen,
                   size_t Offset,
                   char *NameOut,
                   size_t NameCap,
                   size_t *NextOffsetOut)
{
    size_t Pos = Offset;
    size_t OutPos = 0U;
    int Jumped = 0;
    uint32_t Jumps = 0U;

    if (!Packet || !NameOut || NameCap == 0U || Offset >= PacketLen)
        return 0;

    NameOut[0] = '\0';
    while (Pos < PacketLen)
    {
        uint8_t Len = Packet[Pos];

        if (Len == 0U)
        {
            if (!Jumped && NextOffsetOut)
                *NextOffsetOut = Pos + 1U;
            NameOut[OutPos] = '\0';
            return 1;
        }
        if ((Len & 0xC0U) == 0xC0U)
        {
            size_t Target;
            if (Pos + 1U >= PacketLen)
                return 0;
            if (++Jumps > 16U)
                return 0; /* Reject compression pointer loops */
            Target = (size_t)(((uint16_t)(Len & 0x3FU) << 8) | Packet[Pos + 1U]);
            if (Target >= PacketLen || Target == Pos)
                return 0;
            if (!Jumped && NextOffsetOut)
                *NextOffsetOut = Pos + 2U;
            Jumped = 1;
            Pos = Target;
            continue;
        }
        if ((Len & 0xC0U) != 0U)
            return 0; /* Reserved label bits */

        Pos++;
        if (PacketLen - Pos < (size_t)Len)
            return 0;

        if (OutPos > 0U)
        {
            if (OutPos + 1U >= NameCap)
                return 0;
            NameOut[OutPos++] = '.';
        }
        if (OutPos + (size_t)Len >= NameCap)
            return 0;
        memcpy(NameOut + OutPos, Packet + Pos, (size_t)Len);
        OutPos += (size_t)Len;
        Pos += (size_t)Len;
    }

    return 0;
}
