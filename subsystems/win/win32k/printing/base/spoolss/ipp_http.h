/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     HTTP/1.1 POST /ipp/print framing & chunked/content-length response parser
 */

#ifndef LIBERNT_IPP_HTTP_H
#define LIBERNT_IPP_HTTP_H

#include <stdint.h>
#include <stddef.h>
#include "ipp_codec.h"

typedef struct _IPP_HTTP_RESPONSE
{
    uint32_t HttpStatus;
    int IsChunked;
    size_t BodyLen;
    IPP_RESPONSE_HDR IppHeader;
} IPP_HTTP_RESPONSE;

size_t IppHttpBuildPostRequest(const char *Host, const char *Path,
                               const uint8_t *IppPayload, size_t PayloadLen,
                               uint8_t *OutBuf, size_t OutCap);
int IppHttpParseResponse(const uint8_t *RawResp, size_t RawLen,
                         uint8_t *BodyOut, size_t BodyCap,
                         IPP_HTTP_RESPONSE *ParsedOut);

#endif /* LIBERNT_IPP_HTTP_H */
