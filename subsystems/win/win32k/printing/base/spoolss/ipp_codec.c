/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room RFC 8010/8011 IPP Everywhere 2.0 request encoder & response decoder
 */

#include <string.h>
#include "ipp_codec.h"

static size_t AppendAttr(uint8_t *Buf, size_t Cap, size_t Pos,
                         uint8_t Tag, const char *Name, const char *Val)
{
    size_t NLen = strlen(Name);
    size_t VLen = strlen(Val);
    if (Pos + 1U + 2U + NLen + 2U + VLen > Cap)
        return 0;
    Buf[Pos++] = Tag;
    Buf[Pos++] = (uint8_t)(NLen >> 8);
    Buf[Pos++] = (uint8_t)(NLen & 0xFFU);
    memcpy(Buf + Pos, Name, NLen); Pos += NLen;
    Buf[Pos++] = (uint8_t)(VLen >> 8);
    Buf[Pos++] = (uint8_t)(VLen & 0xFFU);
    memcpy(Buf + Pos, Val, VLen); Pos += VLen;
    return Pos;
}

size_t IppEncodeRequest(uint16_t OperationId, uint32_t RequestId,
                        const char *PrinterUri, const char *JobName,
                        const char *DocFormat, uint8_t *OutBuf, size_t OutCap)
{
    size_t Pos = 0;

    if (!PrinterUri || !OutBuf || OutCap < 32U)
        return 0;

    /* IPP 2.0 header (RFC 8010 §3.1.1) */
    OutBuf[Pos++] = 2U;
    OutBuf[Pos++] = 0U;
    OutBuf[Pos++] = (uint8_t)(OperationId >> 8);
    OutBuf[Pos++] = (uint8_t)(OperationId & 0xFFU);
    OutBuf[Pos++] = (uint8_t)(RequestId >> 24);
    OutBuf[Pos++] = (uint8_t)((RequestId >> 16) & 0xFFU);
    OutBuf[Pos++] = (uint8_t)((RequestId >> 8) & 0xFFU);
    OutBuf[Pos++] = (uint8_t)(RequestId & 0xFFU);
    OutBuf[Pos++] = IPP_TAG_OPERATION_ATTRS;

    Pos = AppendAttr(OutBuf, OutCap, Pos, IPP_TAG_CHARSET, "attributes-charset", "utf-8");
    if (!Pos) return 0;
    Pos = AppendAttr(OutBuf, OutCap, Pos, IPP_TAG_NATURAL_LANG, "attributes-natural-language", "en");
    if (!Pos) return 0;
    Pos = AppendAttr(OutBuf, OutCap, Pos, IPP_TAG_URI, "printer-uri", PrinterUri);
    if (!Pos) return 0;

    if (JobName && JobName[0])
    {
        Pos = AppendAttr(OutBuf, OutCap, Pos, IPP_TAG_NAME_WITHOUT_LANG, "job-name", JobName);
        if (!Pos) return 0;
    }
    if (DocFormat && DocFormat[0])
    {
        Pos = AppendAttr(OutBuf, OutCap, Pos, IPP_TAG_MIME_MEDIA_TYPE, "document-format", DocFormat);
        if (!Pos) return 0;
    }

    if (Pos + 1U > OutCap)
        return 0;
    OutBuf[Pos++] = IPP_TAG_END_OF_ATTRS;
    return Pos;
}

int IppDecodeResponseHeader(const uint8_t *Data, size_t Len, IPP_RESPONSE_HDR *Out)
{
    if (!Data || !Out || Len < 9U)
        return 0;
    Out->VersionMajor = Data[0];
    Out->VersionMinor = Data[1];
    Out->StatusCode = (uint16_t)(((uint16_t)Data[2] << 8) | Data[3]);
    Out->RequestId = ((uint32_t)Data[4] << 24) | ((uint32_t)Data[5] << 16) |
                     ((uint32_t)Data[6] << 8) | Data[7];
    return (Out->VersionMajor >= 1U && Out->VersionMajor <= 2U) ? 1 : 0;
}
