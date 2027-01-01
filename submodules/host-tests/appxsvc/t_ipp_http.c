/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     IPP Everywhere HTTP/1.1 POST framing & chunked/content-length response tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../subsystems/win/win32k/printing/base/spoolss/ipp_codec.c"
#include "../../subsystems/win/win32k/printing/base/spoolss/ipp_http.c"

int main(void)
{
    uint8_t IppReq[256], HttpReq[512];
    uint8_t Body[128];
    IPP_HTTP_RESPONSE Parsed;
    size_t IppLen, HttpLen;

    IppLen = IppEncodeRequest(IPP_OP_PRINT_JOB, 7U, "ipp://printer.local/ipp/print",
                              "doc.pdf", "application/pdf", IppReq, sizeof(IppReq));
    HOST_CHECK(IppLen > 16U);

    HttpLen = IppHttpBuildPostRequest("printer.local:631", "/ipp/print", IppReq, IppLen, HttpReq, sizeof(HttpReq));
    HOST_CHECK(HttpLen > IppLen);
    HOST_CHECK(memcmp(HttpReq, "POST /ipp/print HTTP/1.1\r\n", 26U) == 0);
    HOST_CHECK(memcmp(HttpReq + (HttpLen - IppLen), IppReq, IppLen) == 0);

    /* Content-Length HTTP 200 IPP response */
    {
        const uint8_t RespCl[] =
            "HTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nContent-Length: 9\r\n\r\n"
            "\x02\x00\x00\x00\x00\x00\x00\x07\x03";
        HOST_CHECK(IppHttpParseResponse(RespCl, sizeof(RespCl) - 1U, Body, sizeof(Body), &Parsed) == 1);
        HOST_CHECK(Parsed.HttpStatus == 200U && Parsed.IsChunked == 0 && Parsed.BodyLen == 9U);
        HOST_CHECK(Parsed.IppHeader.VersionMajor == 2U && Parsed.IppHeader.StatusCode == IPP_STATUS_OK &&
                   Parsed.IppHeader.RequestId == 7U);
    }

    /* Transfer-Encoding: chunked HTTP 200 IPP response (split into 4 + 5 byte chunks) */
    {
        const uint8_t RespCh[] =
            "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
            "4\r\n\x02\x00\x00\x00\r\n"
            "5\r\n\x00\x00\x00\x09\x03\r\n"
            "0\r\n\r\n";
        HOST_CHECK(IppHttpParseResponse(RespCh, sizeof(RespCh) - 1U, Body, sizeof(Body), &Parsed) == 1);
        HOST_CHECK(Parsed.HttpStatus == 200U && Parsed.IsChunked == 1 && Parsed.BodyLen == 9U);
        HOST_CHECK(Parsed.IppHeader.RequestId == 9U && Parsed.IppHeader.StatusCode == IPP_STATUS_OK);
    }

    HOST_CHECK_DONE();
}
