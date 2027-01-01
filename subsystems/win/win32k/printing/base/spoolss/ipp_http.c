/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     HTTP/1.1 POST /ipp/print framing & chunked/content-length response parser
 */

#include <string.h>
#include "ipp_http.h"

static size_t AppendStr(uint8_t *Buf, size_t Cap, size_t Pos, const char *S)
{
    size_t Len = strlen(S);
    if (Pos + Len > Cap)
        return 0;
    memcpy(Buf + Pos, S, Len);
    return Pos + Len;
}

static size_t AppendDec(uint8_t *Buf, size_t Cap, size_t Pos, size_t Val)
{
    char Tmp[24];
    size_t n = 0;
    if (Val == 0U)
    {
        Tmp[n++] = '0';
    }
    else
    {
        while (Val > 0U && n < sizeof(Tmp))
        {
            Tmp[n++] = (char)('0' + (Val % 10U));
            Val /= 10U;
        }
    }
    if (Pos + n > Cap)
        return 0;
    while (n > 0U)
        Buf[Pos++] = (uint8_t)Tmp[--n];
    return Pos;
}

static int AsciiStartsWithI(const uint8_t *Buf, size_t Len, const char *Prefix)
{
    size_t i = 0;
    while (Prefix[i] != '\0')
    {
        uint8_t a, b;
        if (i >= Len)
            return 0;
        a = Buf[i];
        b = (uint8_t)Prefix[i];
        if (a >= 'A' && a <= 'Z') a = (uint8_t)(a + 32U);
        if (b >= 'A' && b <= 'Z') b = (uint8_t)(b + 32U);
        if (a != b)
            return 0;
        i++;
    }
    return 1;
}

static int ContainsTokenI(const uint8_t *Buf, size_t Len, const char *Needle)
{
    size_t NLen = strlen(Needle);
    size_t i;
    if (NLen == 0U || NLen > Len)
        return 0;
    for (i = 0; i <= Len - NLen; ++i)
    {
        if (AsciiStartsWithI(Buf + i, Len - i, Needle))
            return 1;
    }
    return 0;
}

size_t IppHttpBuildPostRequest(const char *Host, const char *Path,
                               const uint8_t *IppPayload, size_t PayloadLen,
                               uint8_t *OutBuf, size_t OutCap)
{
    size_t Pos = 0;
    if (!Host || !Host[0] || !Path || Path[0] != '/' || !IppPayload || PayloadLen == 0U || !OutBuf)
        return 0;

    Pos = AppendStr(OutBuf, OutCap, Pos, "POST ");
    if (!Pos) return 0;
    Pos = AppendStr(OutBuf, OutCap, Pos, Path);
    if (!Pos) return 0;
    Pos = AppendStr(OutBuf, OutCap, Pos, " HTTP/1.1\r\nHost: ");
    if (!Pos) return 0;
    Pos = AppendStr(OutBuf, OutCap, Pos, Host);
    if (!Pos) return 0;
    Pos = AppendStr(OutBuf, OutCap, Pos, "\r\nContent-Type: application/ipp\r\nContent-Length: ");
    if (!Pos) return 0;
    Pos = AppendDec(OutBuf, OutCap, Pos, PayloadLen);
    if (!Pos) return 0;
    Pos = AppendStr(OutBuf, OutCap, Pos, "\r\nConnection: close\r\n\r\n");
    if (!Pos || Pos + PayloadLen > OutCap)
        return 0;

    memcpy(OutBuf + Pos, IppPayload, PayloadLen);
    return Pos + PayloadLen;
}

static int DecodeChunked(const uint8_t *Src, size_t SrcLen, uint8_t *Dst, size_t DstCap, size_t *OutLen)
{
    size_t Pos = 0, Written = 0;
    while (Pos < SrcLen)
    {
        size_t ChunkLen = 0;
        int Digits = 0;
        while (Pos < SrcLen && Src[Pos] != '\r' && Src[Pos] != ';')
        {
            uint8_t c = Src[Pos];
            uint32_t d;
            if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
            else return 0;
            if (ChunkLen > (SIZE_MAX >> 4))
                return 0;
            ChunkLen = (ChunkLen << 4) | d;
            Digits++;
            Pos++;
        }
        if (Digits == 0)
            return 0;
        while (Pos < SrcLen && Src[Pos] != '\r')
            Pos++;
        if (Pos + 1U >= SrcLen || Src[Pos] != '\r' || Src[Pos + 1U] != '\n')
            return 0;
        Pos += 2U;

        if (ChunkLen == 0U)
        {
            *OutLen = Written;
            return 1;
        }
        if (ChunkLen > SrcLen - Pos || Written + ChunkLen > DstCap)
            return 0;
        memcpy(Dst + Written, Src + Pos, ChunkLen);
        Written += ChunkLen;
        Pos += ChunkLen;
        if (Pos + 1U >= SrcLen || Src[Pos] != '\r' || Src[Pos + 1U] != '\n')
            return 0;
        Pos += 2U;
    }
    return 0;
}

int IppHttpParseResponse(const uint8_t *RawResp, size_t RawLen,
                         uint8_t *BodyOut, size_t BodyCap,
                         IPP_HTTP_RESPONSE *ParsedOut)
{
    size_t HdrEnd = 0, i;
    int FoundEnd = 0;
    uint32_t Status = 0;
    int HasContentLen = 0, IsChunked = 0;
    size_t ContentLen = 0;
    size_t LineStart;

    if (!RawResp || !BodyOut || !ParsedOut || RawLen < 16U)
        return 0;

    memset(ParsedOut, 0, sizeof(*ParsedOut));

    for (i = 0; i + 3U < RawLen; ++i)
    {
        if (RawResp[i] == '\r' && RawResp[i + 1U] == '\n' &&
            RawResp[i + 2U] == '\r' && RawResp[i + 3U] == '\n')
        {
            HdrEnd = i + 4U;
            FoundEnd = 1;
            break;
        }
    }
    if (!FoundEnd)
        return 0;

    /* Status line: HTTP/1.x NNN ... */
    if (HdrEnd < 12U || memcmp(RawResp, "HTTP/1.", 7U) != 0 || RawResp[8] != ' ')
        return 0;
    for (i = 9U; i < 12U; ++i)
    {
        if (RawResp[i] < '0' || RawResp[i] > '9')
            return 0;
        Status = Status * 10U + (uint32_t)(RawResp[i] - '0');
    }
    ParsedOut->HttpStatus = Status;

    /* Scan headers */
    LineStart = 0;
    for (i = 0; i + 1U < HdrEnd; ++i)
    {
        if (RawResp[i] == '\r' && RawResp[i + 1U] == '\n')
        {
            size_t LineLen = i - LineStart;
            const uint8_t *Line = RawResp + LineStart;
            if (LineStart > 0U && LineLen > 0U)
            {
                if (AsciiStartsWithI(Line, LineLen, "content-length:"))
                {
                    size_t p = 15U;
                    size_t Val = 0;
                    int Digits = 0;
                    while (p < LineLen && (Line[p] == ' ' || Line[p] == '\t')) p++;
                    while (p < LineLen && Line[p] >= '0' && Line[p] <= '9')
                    {
                        if (Val > (SIZE_MAX / 10U)) return 0;
                        Val = Val * 10U + (size_t)(Line[p] - '0');
                        Digits++;
                        p++;
                    }
                    if (Digits == 0) return 0;
                    ContentLen = Val;
                    HasContentLen = 1;
                }
                else if (AsciiStartsWithI(Line, LineLen, "transfer-encoding:") &&
                         ContainsTokenI(Line + 18U, LineLen - 18U, "chunked"))
                {
                    IsChunked = 1;
                }
            }
            LineStart = i + 2U;
            i++;
        }
    }

    ParsedOut->IsChunked = IsChunked;
    if (IsChunked)
    {
        size_t Decoded = 0;
        if (!DecodeChunked(RawResp + HdrEnd, RawLen - HdrEnd, BodyOut, BodyCap, &Decoded))
            return 0;
        ParsedOut->BodyLen = Decoded;
    }
    else if (HasContentLen)
    {
        if (ContentLen > RawLen - HdrEnd || ContentLen > BodyCap)
            return 0;
        memcpy(BodyOut, RawResp + HdrEnd, ContentLen);
        ParsedOut->BodyLen = ContentLen;
    }
    else
    {
        size_t Rem = RawLen - HdrEnd;
        if (Rem > BodyCap)
            return 0;
        memcpy(BodyOut, RawResp + HdrEnd, Rem);
        ParsedOut->BodyLen = Rem;
    }

    if (Status == 200U && ParsedOut->BodyLen >= 8U)
    {
        if (!IppDecodeResponseHeader(BodyOut, ParsedOut->BodyLen, &ParsedOut->IppHeader))
            return 0;
    }
    return 1;
}
