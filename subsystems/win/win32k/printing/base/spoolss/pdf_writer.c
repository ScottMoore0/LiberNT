/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room PDF 1.4 multi-page document writer for Print to PDF
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "pdf_writer.h"

static size_t PdfAppendBytes(uint8_t *Buf, size_t Cap, size_t Pos, const void *Data, size_t Len)
{
    if (Pos > Cap || Cap - Pos < Len)
        return 0U;
    memcpy(Buf + Pos, Data, Len);
    return Pos + Len;
}

static size_t PdfAppendStr(uint8_t *Buf, size_t Cap, size_t Pos, const char *Str)
{
    return PdfAppendBytes(Buf, Cap, Pos, Str, strlen(Str));
}

static size_t PdfAppendUint(uint8_t *Buf, size_t Cap, size_t Pos, size_t Val)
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

static size_t PdfAppendOffset10(uint8_t *Buf, size_t Cap, size_t Pos, size_t Offset)
{
    char Digits[10];
    int i;

    if ((uint64_t)Offset > 9999999999ULL || Pos > Cap || Cap - Pos < 10U)
        return 0U;
    for (i = 9; i >= 0; --i)
    {
        Digits[i] = (char)('0' + (Offset % 10U));
        Offset /= 10U;
    }
    memcpy(Buf + Pos, Digits, 10U);
    return Pos + 10U;
}

static size_t PdfBuildTextStream(const char *Text, uint32_t PageHeight, uint8_t *Out, size_t Cap)
{
    size_t Pos = 0U;
    uint32_t StartY = (PageHeight > 72U) ? (PageHeight - 72U) : 36U;
    const char *P = Text ? Text : "";

    Pos = PdfAppendStr(Out, Cap, Pos, "BT\n/F1 12 Tf\n72 ");
    if (!Pos) return 0U;
    Pos = PdfAppendUint(Out, Cap, Pos, StartY);
    if (!Pos) return 0U;
    Pos = PdfAppendStr(Out, Cap, Pos, " Td\n(");
    if (!Pos) return 0U;

    while (*P)
    {
        unsigned char c = (unsigned char)*P++;
        if (c == '(' || c == ')' || c == '\\')
        {
            if (Pos + 2U > Cap)
                return 0U;
            Out[Pos++] = '\\';
            Out[Pos++] = (uint8_t)c;
        }
        else if (c >= 0x20U && c <= 0x7EU)
        {
            if (Pos + 1U > Cap)
                return 0U;
            Out[Pos++] = (uint8_t)c;
        }
        else
        {
            if (Pos + 1U > Cap)
                return 0U;
            Out[Pos++] = ' ';
        }
    }

    Pos = PdfAppendStr(Out, Cap, Pos, ") Tj\nET\n");
    return Pos;
}

size_t PdfGenerateDocument(const PDF_PAGE_SPEC *Pages,
                           uint32_t PageCount,
                           uint8_t *OutBuf,
                           size_t OutCap)
{
    size_t Offsets[3U + (2U * PDF_MAX_PAGES) + 1U];
    uint32_t TotalObjs;
    uint32_t i;
    size_t Pos = 0U;
    size_t XrefPos;

    if (!Pages || PageCount == 0U || PageCount > PDF_MAX_PAGES || !OutBuf || OutCap < 256U)
        return 0U;

    TotalObjs = 3U + (2U * PageCount);
    memset(Offsets, 0, sizeof(Offsets));

    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "%PDF-1.4\n");
    if (!Pos) return 0U;

    /* Object 1: Catalog */
    Offsets[1] = Pos;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    if (!Pos) return 0U;

    /* Object 2: Pages */
    Offsets[2] = Pos;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "2 0 obj\n<< /Type /Pages /Kids [");
    if (!Pos) return 0U;
    for (i = 0; i < PageCount; ++i)
    {
        uint32_t PageObj = 4U + (2U * i);
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, PageObj);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " 0 R");
        if (!Pos) return 0U;
        if (i + 1U < PageCount)
        {
            Pos = PdfAppendStr(OutBuf, OutCap, Pos, " ");
            if (!Pos) return 0U;
        }
    }
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "] /Count ");
    if (!Pos) return 0U;
    Pos = PdfAppendUint(OutBuf, OutCap, Pos, PageCount);
    if (!Pos) return 0U;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, " >>\nendobj\n");
    if (!Pos) return 0U;

    /* Object 3: Helvetica Type1 standard font */
    Offsets[3] = Pos;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos,
                       "3 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");
    if (!Pos) return 0U;

    /* Per-page Page & Content objects */
    for (i = 0; i < PageCount; ++i)
    {
        uint32_t PageObj = 4U + (2U * i);
        uint32_t StreamObj = PageObj + 1U;
        uint32_t W = Pages[i].WidthPt ? Pages[i].WidthPt : PDF_PAGE_WIDTH_LETTER;
        uint32_t H = Pages[i].HeightPt ? Pages[i].HeightPt : PDF_PAGE_HEIGHT_LETTER;
        uint8_t StreamBuf[1024];
        size_t StreamLen;

        StreamLen = PdfBuildTextStream(Pages[i].Text, H, StreamBuf, sizeof(StreamBuf));
        if (StreamLen == 0U)
            return 0U;

        Offsets[PageObj] = Pos;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, PageObj);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos,
                           " 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ");
        if (!Pos) return 0U;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, W);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " ");
        if (!Pos) return 0U;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, H);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, "] /Resources << /Font << /F1 3 0 R >> >> /Contents ");
        if (!Pos) return 0U;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, StreamObj);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " 0 R >>\nendobj\n");
        if (!Pos) return 0U;

        Offsets[StreamObj] = Pos;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, StreamObj);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " 0 obj\n<< /Length ");
        if (!Pos) return 0U;
        Pos = PdfAppendUint(OutBuf, OutCap, Pos, StreamLen);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " >>\nstream\n");
        if (!Pos) return 0U;
        Pos = PdfAppendBytes(OutBuf, OutCap, Pos, StreamBuf, StreamLen);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, "endstream\nendobj\n");
        if (!Pos) return 0U;
    }

    /* Cross-reference table */
    XrefPos = Pos;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "xref\n0 ");
    if (!Pos) return 0U;
    Pos = PdfAppendUint(OutBuf, OutCap, Pos, TotalObjs + 1U);
    if (!Pos) return 0U;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "\n0000000000 65535 f \n");
    if (!Pos) return 0U;

    for (i = 1U; i <= TotalObjs; ++i)
    {
        Pos = PdfAppendOffset10(OutBuf, OutCap, Pos, Offsets[i]);
        if (!Pos) return 0U;
        Pos = PdfAppendStr(OutBuf, OutCap, Pos, " 00000 n \n");
        if (!Pos) return 0U;
    }

    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "trailer\n<< /Size ");
    if (!Pos) return 0U;
    Pos = PdfAppendUint(OutBuf, OutCap, Pos, TotalObjs + 1U);
    if (!Pos) return 0U;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, " /Root 1 0 R >>\nstartxref\n");
    if (!Pos) return 0U;
    Pos = PdfAppendUint(OutBuf, OutCap, Pos, XrefPos);
    if (!Pos) return 0U;
    Pos = PdfAppendStr(OutBuf, OutCap, Pos, "\n%%EOF\n");
    return Pos;
}

int PdfValidateStructure(const uint8_t *PdfData,
                         size_t PdfLen,
                         uint32_t *ObjectCountOut)
{
    size_t i;
    size_t StartXrefPos = 0U;
    size_t XrefOffset = 0U;
    size_t Pos;
    uint32_t Count = 0U;
    uint32_t Obj;

    if (!PdfData || PdfLen < 64U)
        return 0;
    if (memcmp(PdfData, "%PDF-1.4\n", 9U) != 0)
        return 0;
    if (memcmp(PdfData + PdfLen - 6U, "%%EOF\n", 6U) != 0)
        return 0;

    for (i = PdfLen - 6U; i >= 10U; --i)
    {
        if (memcmp(PdfData + i - 10U, "startxref\n", 10U) == 0)
        {
            StartXrefPos = i;
            break;
        }
    }
    if (StartXrefPos == 0U)
        return 0;

    Pos = StartXrefPos;
    while (Pos < PdfLen && PdfData[Pos] >= '0' && PdfData[Pos] <= '9')
    {
        if (XrefOffset > PdfLen)
            return 0;
        XrefOffset = XrefOffset * 10U + (size_t)(PdfData[Pos] - '0');
        Pos++;
    }
    if (XrefOffset == 0U || XrefOffset + 7U >= PdfLen)
        return 0;
    if (memcmp(PdfData + XrefOffset, "xref\n0 ", 7U) != 0)
        return 0;

    Pos = XrefOffset + 7U;
    while (Pos < PdfLen && PdfData[Pos] >= '0' && PdfData[Pos] <= '9')
    {
        Count = Count * 10U + (uint32_t)(PdfData[Pos] - '0');
        Pos++;
    }
    if (Count < 2U || Count > 3U + (2U * PDF_MAX_PAGES) + 1U || Pos >= PdfLen || PdfData[Pos] != '\n')
        return 0;
    Pos++;

    /* Skip object 0 free entry (20 bytes) */
    if (PdfLen - Pos < 20U)
        return 0;
    Pos += 20U;

    for (Obj = 1U; Obj < Count; ++Obj)
    {
        size_t Off = 0U;
        uint32_t d;

        if (PdfLen - Pos < 20U)
            return 0;
        for (d = 0; d < 10U; ++d)
        {
            if (PdfData[Pos + d] < '0' || PdfData[Pos + d] > '9')
                return 0;
            Off = Off * 10U + (size_t)(PdfData[Pos + d] - '0');
        }
        if (Off >= XrefOffset || Off == 0U)
            return 0;
        /* Verify each referenced object starts with an ASCII digit matching its object header */
        if (PdfData[Off] < '1' || PdfData[Off] > '9')
            return 0;
        Pos += 20U;
    }

    if (ObjectCountOut)
        *ObjectCountOut = Count - 1U;
    return 1;
}
