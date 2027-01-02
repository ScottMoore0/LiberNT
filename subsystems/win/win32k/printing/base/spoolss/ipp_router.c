/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Built-in Print-to-PDF and IPP Everywhere URI parser and Print-Job framing helpers
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "ipp_codec.h"
#include "ipp_router.h"

static int AsciiEqI(const char *A, const char *B)
{
    while (*A && *B)
    {
        unsigned char ca = (unsigned char)*A++;
        unsigned char cb = (unsigned char)*B++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + 32U);
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + 32U);
        if (ca != cb)
            return 0;
    }
    return (*A == '\0' && *B == '\0');
}

static int AsciiStartsI(const char *S, const char *Prefix)
{
    while (*Prefix)
    {
        unsigned char ca = (unsigned char)*S++;
        unsigned char cb = (unsigned char)*Prefix++;
        if (ca == 0U)
            return 0;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + 32U);
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + 32U);
        if (ca != cb)
            return 0;
    }
    return 1;
}

static int HasControlOrSpace(const char *S)
{
    while (*S)
    {
        unsigned char c = (unsigned char)*S++;
        if (c <= 0x20U || c >= 0x7FU)
            return 1;
    }
    return 0;
}

uint32_t SpoolssMatchBuiltinPrinter(const char *PrinterName)
{
    if (!PrinterName || !PrinterName[0])
        return SPOOLSS_BUILTIN_NONE;

    if (AsciiEqI(PrinterName, "Microsoft Print to PDF") ||
        AsciiEqI(PrinterName, "LiberNT Print to PDF"))
    {
        return SPOOLSS_BUILTIN_PDF;
    }

    if (AsciiStartsI(PrinterName, "ipp://") || AsciiStartsI(PrinterName, "http://"))
        return SPOOLSS_BUILTIN_IPP;

    return SPOOLSS_BUILTIN_NONE;
}

int IppParsePrinterUri(const char *Uri, IPP_ENDPOINT *Out)
{
    const char *P;
    const char *HostStart;
    const char *HostEnd;
    const char *PathStart;
    size_t HostLen;
    size_t PathLen;
    uint32_t Port;

    if (!Uri || !Out || HasControlOrSpace(Uri))
        return 0;

    memset(Out, 0, sizeof(*Out));
    if (AsciiStartsI(Uri, "ipp://"))
    {
        P = Uri + 6U;
        Port = 631U;
    }
    else if (AsciiStartsI(Uri, "http://"))
    {
        P = Uri + 7U;
        Port = 80U;
    }
    else
    {
        return 0;
    }

    HostStart = P;
    while (*P && *P != ':' && *P != '/')
        P++;
    HostEnd = P;
    HostLen = (size_t)(HostEnd - HostStart);
    if (HostLen == 0U || HostLen >= sizeof(Out->Host))
        return 0;

    if (*P == ':')
    {
        uint32_t ParsedPort = 0U;
        P++;
        if (*P < '0' || *P > '9')
            return 0;
        while (*P >= '0' && *P <= '9')
        {
            ParsedPort = ParsedPort * 10U + (uint32_t)(*P - '0');
            if (ParsedPort > 65535U)
                return 0;
            P++;
        }
        if (ParsedPort == 0U || (*P != '\0' && *P != '/'))
            return 0;
        Port = ParsedPort;
    }

    if (*P == '\0')
    {
        PathStart = "/ipp/print";
        PathLen = 10U;
    }
    else if (*P == '/')
    {
        PathStart = P;
        PathLen = strlen(PathStart);
        if (PathLen == 0U || PathLen >= sizeof(Out->Path))
            return 0;
    }
    else
    {
        return 0;
    }

    if (strlen(Uri) >= sizeof(Out->PrinterUri))
        return 0;

    memcpy(Out->Host, HostStart, HostLen);
    Out->Host[HostLen] = '\0';
    memcpy(Out->Path, PathStart, PathLen);
    Out->Path[PathLen] = '\0';
    Out->Port = (uint16_t)Port;
    memcpy(Out->PrinterUri, Uri, strlen(Uri) + 1U);
    return 1;
}

size_t IppBuildPrintJobPayload(uint32_t RequestId,
                               const char *PrinterUri,
                               const char *JobName,
                               const char *DocFormat,
                               const uint8_t *DocData,
                               size_t DocLen,
                               uint8_t *OutBuf,
                               size_t OutCap)
{
    size_t HdrLen;

    if (!PrinterUri || !DocData || DocLen == 0U || !OutBuf)
        return 0U;

    HdrLen = IppEncodeRequest(IPP_OP_PRINT_JOB, RequestId, PrinterUri, JobName, DocFormat, OutBuf, OutCap);
    if (HdrLen == 0U || DocLen > OutCap - HdrLen)
        return 0U;

    memcpy(OutBuf + HdrLen, DocData, DocLen);
    return HdrLen + DocLen;
}
