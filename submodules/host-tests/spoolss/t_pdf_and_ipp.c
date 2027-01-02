/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Print-to-PDF 1.4 generator and IPP Everywhere response attribute parser tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "subsystems/win/win32k/printing/base/spoolss/pdf_writer.c"
#include "subsystems/win/win32k/printing/base/spoolss/ipp_codec.c"
#include "subsystems/win/win32k/printing/base/spoolss/ipp_router.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

static size_t AppendRawAttr(uint8_t *Buf, size_t Pos, uint8_t Tag, const char *Name, const void *Val, uint16_t VLen)
{
    uint16_t NLen = (uint16_t)strlen(Name);
    Buf[Pos++] = Tag;
    Buf[Pos++] = (uint8_t)(NLen >> 8);
    Buf[Pos++] = (uint8_t)(NLen & 0xFFU);
    memcpy(Buf + Pos, Name, NLen); Pos += NLen;
    Buf[Pos++] = (uint8_t)(VLen >> 8);
    Buf[Pos++] = (uint8_t)(VLen & 0xFFU);
    memcpy(Buf + Pos, Val, VLen); Pos += VLen;
    return Pos;
}

int main(void)
{
    PDF_PAGE_SPEC Pages[2];
    uint8_t Pdf[4096];
    size_t PdfLen;
    uint32_t ObjCount = 0U;
    uint8_t IppResp[512];
    size_t Pos = 0U;
    IPP_PARSED_ATTRS Attrs;
    const uint8_t JobIdBe[4] = { 0, 0, 0, 42 };
    const uint8_t JobStateBe[4] = { 0, 0, 0, 9 };    /* completed */
    const uint8_t PrnStateBe[4] = { 0, 0, 0, 3 };    /* idle */

    /* 1. Multi-page PDF 1.4 generation with special character escaping & exact xref verification */
    Pages[0].WidthPt = 612U;
    Pages[0].HeightPt = 792U;
    Pages[0].Text = "LiberNT (Print\\PDF) Page 1";
    Pages[1].WidthPt = 595U;
    Pages[1].HeightPt = 842U;
    Pages[1].Text = "Page 2 A4 Output";

    CHECK(PdfGenerateDocument(NULL, 1U, Pdf, sizeof(Pdf)) == 0U);
    CHECK(PdfGenerateDocument(Pages, 0U, Pdf, sizeof(Pdf)) == 0U);
    CHECK(PdfGenerateDocument(Pages, 2U, Pdf, 100U) == 0U);

    PdfLen = PdfGenerateDocument(Pages, 2U, Pdf, sizeof(Pdf));
    CHECK(PdfLen > 400U && PdfLen < sizeof(Pdf));
    CHECK(PdfValidateStructure(Pdf, PdfLen, &ObjCount) == 1);
    CHECK(ObjCount == 7U); /* Catalog, Pages, Font, 2*(Page + Stream) */
    CHECK(strstr((const char *)Pdf, "LiberNT \\(Print\\\\PDF\\) Page 1") != NULL);

    /* Corrupted %%EOF or truncated PDF rejected by validator */
    CHECK(PdfValidateStructure(Pdf, PdfLen - 1U, &ObjCount) == 0);
    Pdf[0] = 'X';
    CHECK(PdfValidateStructure(Pdf, PdfLen, &ObjCount) == 0);

    /* 2. IPP Everywhere 2.0 response attribute parsing (including multi-valued document-format-supported) */
    IppResp[Pos++] = 2U; IppResp[Pos++] = 0U; /* IPP 2.0 */
    IppResp[Pos++] = 0U; IppResp[Pos++] = 0U; /* successful-ok */
    IppResp[Pos++] = 0U; IppResp[Pos++] = 0U; IppResp[Pos++] = 0U; IppResp[Pos++] = 7U; /* RequestId=7 */
    IppResp[Pos++] = IPP_TAG_OPERATION_ATTRS;
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_TEXT_WITHOUT_LANG, "status-message", "successful-ok", 13U);
    IppResp[Pos++] = IPP_TAG_PRINTER_ATTRS;
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_NAME_WITHOUT_LANG, "printer-name", "LiberNT-IPP", 11U);
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_ENUM, "printer-state", PrnStateBe, 4U);
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_MIME_MEDIA_TYPE, "document-format-supported", "application/pdf", 15U);
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_MIME_MEDIA_TYPE, "", "image/pwg-raster", 16U); /* Additional value */
    IppResp[Pos++] = IPP_TAG_JOB_ATTRS;
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_INTEGER, "job-id", JobIdBe, 4U);
    Pos = AppendRawAttr(IppResp, Pos, IPP_TAG_ENUM, "job-state", JobStateBe, 4U);
    IppResp[Pos++] = IPP_TAG_END_OF_ATTRS;

    CHECK(IppParseResponseAttributes(IppResp, Pos, &Attrs) == 1);
    CHECK(Attrs.Header.RequestId == 7U && Attrs.Header.StatusCode == IPP_STATUS_OK);
    CHECK(Attrs.JobId == 42 && Attrs.JobState == 9 && Attrs.PrinterState == 3);
    CHECK(Attrs.SupportsPdf == 1 && Attrs.SupportsPwgRaster == 1);
    CHECK(strcmp(Attrs.PrinterName, "LiberNT-IPP") == 0);
    CHECK(strcmp(Attrs.StatusMessage, "successful-ok") == 0);
    CHECK(Attrs.AttributeCount == 7U);

    /* Missing end-of-attributes tag or truncated attribute value rejected cleanly */
    CHECK(IppParseResponseAttributes(IppResp, Pos - 1U, &Attrs) == 0);
    CHECK(IppParseResponseAttributes(IppResp, 15U, &Attrs) == 0);


    {
        IPP_ENDPOINT Ep;
        uint8_t JobBuf[4096];
        size_t JobLen;

        CHECK(SpoolssMatchBuiltinPrinter("Microsoft Print to PDF") == SPOOLSS_BUILTIN_PDF);
        CHECK(SpoolssMatchBuiltinPrinter("libernt print to pdf") == SPOOLSS_BUILTIN_PDF);
        CHECK(SpoolssMatchBuiltinPrinter("ipp://10.0.2.2:1631/ipp/print") == SPOOLSS_BUILTIN_IPP);
        CHECK(SpoolssMatchBuiltinPrinter("http://10.0.2.2:1631/ipp/print") == SPOOLSS_BUILTIN_IPP);
        CHECK(SpoolssMatchBuiltinPrinter("HP LaserJet") == SPOOLSS_BUILTIN_NONE);
        CHECK(SpoolssMatchBuiltinPrinter(NULL) == SPOOLSS_BUILTIN_NONE);

        CHECK(IppParsePrinterUri("ipp://10.0.2.2/ipp/print", &Ep) == 1);
        CHECK(Ep.Port == 631U && strcmp(Ep.Host, "10.0.2.2") == 0 && strcmp(Ep.Path, "/ipp/print") == 0);
        CHECK(IppParsePrinterUri("http://10.0.2.2:1631/printers/pdf", &Ep) == 1);
        CHECK(Ep.Port == 1631U && strcmp(Ep.Host, "10.0.2.2") == 0 && strcmp(Ep.Path, "/printers/pdf") == 0);
        CHECK(IppParsePrinterUri("ipp://10.0.2.2", &Ep) == 1 && strcmp(Ep.Path, "/ipp/print") == 0);
        CHECK(IppParsePrinterUri("ipp://10.0.2.2:0/ipp/print", &Ep) == 0);
        CHECK(IppParsePrinterUri("ipp://10.0.2.2:70000/ipp/print", &Ep) == 0);
        CHECK(IppParsePrinterUri("ipp://10.0.2.2/ipp\r\nX-Inject: 1", &Ep) == 0);
        CHECK(IppParsePrinterUri("ftp://10.0.2.2/ipp/print", &Ep) == 0);
        CHECK(IppParsePrinterUri("ipp:///ipp/print", &Ep) == 0);

        Pdf[0] = '%';
        JobLen = IppBuildPrintJobPayload(7U, "ipp://10.0.2.2:1631/ipp/print", "TestJob",
                                         "application/pdf", Pdf, PdfLen, JobBuf, sizeof(JobBuf));
        CHECK(JobLen > PdfLen && memcmp(JobBuf + (JobLen - PdfLen), Pdf, PdfLen) == 0);
        CHECK(JobBuf[2] == 0U && JobBuf[3] == (uint8_t)IPP_OP_PRINT_JOB);
        CHECK(IppBuildPrintJobPayload(7U, "ipp://10.0.2.2:1631/ipp/print", "TestJob",
                                      "application/pdf", Pdf, PdfLen, JobBuf, 32U) == 0U);
        CHECK(IppBuildPrintJobPayload(7U, "ipp://10.0.2.2:1631/ipp/print", "TestJob",
                                      "application/pdf", Pdf, 0U, JobBuf, sizeof(JobBuf)) == 0U);
    }

    if (Failures)
    {
        fprintf(stderr, "t_pdf_and_ipp: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
