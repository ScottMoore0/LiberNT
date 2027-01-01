/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     RFC 8010/8011 IPP Everywhere driverless printing codec unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../subsystems/win/win32k/printing/base/spoolss/ipp_codec.c"

int main(void)
{
    uint8_t Buf[512];
    size_t Len;
    IPP_RESPONSE_HDR Hdr;
    uint8_t Resp[10] = { 2, 0, 0, 0, 0, 0, 0, 42, IPP_TAG_END_OF_ATTRS, 0 };

    Len = IppEncodeRequest(IPP_OP_PRINT_JOB, 42U, "ipp://printer.local:631/ipp/print",
                           "TestDoc.pdf", "application/pdf", Buf, sizeof(Buf));
    HOST_CHECK(Len > 60U);
    HOST_CHECK(Buf[0] == 2U && Buf[1] == 0U && Buf[3] == IPP_OP_PRINT_JOB);
    HOST_CHECK(Buf[Len - 1] == IPP_TAG_END_OF_ATTRS);

    HOST_CHECK(IppDecodeResponseHeader(Resp, sizeof(Resp), &Hdr) == 1);
    HOST_CHECK(Hdr.VersionMajor == 2U && Hdr.StatusCode == IPP_STATUS_OK && Hdr.RequestId == 42U);

    HOST_CHECK_DONE();
}
