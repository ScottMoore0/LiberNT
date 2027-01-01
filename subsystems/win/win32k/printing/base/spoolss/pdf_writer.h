/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room PDF 1.4 multi-page document writer for Print to PDF
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef LIBERNT_SPOOLSS_PDF_WRITER_H
#define LIBERNT_SPOOLSS_PDF_WRITER_H

#include <stdint.h>
#include <stddef.h>

#define PDF_MAX_PAGES           64U
#define PDF_PAGE_WIDTH_LETTER   612U
#define PDF_PAGE_HEIGHT_LETTER  792U

typedef struct _PDF_PAGE_SPEC
{
    uint32_t    WidthPt;
    uint32_t    HeightPt;
    const char *Text;
} PDF_PAGE_SPEC;

size_t PdfGenerateDocument(const PDF_PAGE_SPEC *Pages,
                           uint32_t PageCount,
                           uint8_t *OutBuf,
                           size_t OutCap);

int PdfValidateStructure(const uint8_t *PdfData,
                         size_t PdfLen,
                         uint32_t *ObjectCountOut);

#endif /* LIBERNT_SPOOLSS_PDF_WRITER_H */
