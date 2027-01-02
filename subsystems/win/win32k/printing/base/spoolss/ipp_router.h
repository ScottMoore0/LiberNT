/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Built-in Print-to-PDF and IPP Everywhere URI parser and Print-Job framing helpers
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_SPOOLSS_IPP_ROUTER_H
#define LIBERNT_SPOOLSS_IPP_ROUTER_H

#include <stdint.h>
#include <stddef.h>

#define SPOOLSS_BUILTIN_NONE        0U
#define SPOOLSS_BUILTIN_PDF         1U
#define SPOOLSS_BUILTIN_IPP         2U

#define IPP_URI_HOST_MAX            128U
#define IPP_URI_PATH_MAX            192U
#define IPP_URI_FULL_MAX            360U

typedef struct _IPP_ENDPOINT
{
    uint16_t Port;
    uint16_t Reserved;
    char     Host[IPP_URI_HOST_MAX];
    char     Path[IPP_URI_PATH_MAX];
    char     PrinterUri[IPP_URI_FULL_MAX];
} IPP_ENDPOINT;

uint32_t SpoolssMatchBuiltinPrinter(const char *PrinterName);
int IppParsePrinterUri(const char *Uri, IPP_ENDPOINT *Out);
size_t IppBuildPrintJobPayload(uint32_t RequestId,
                               const char *PrinterUri,
                               const char *JobName,
                               const char *DocFormat,
                               const uint8_t *DocData,
                               size_t DocLen,
                               uint8_t *OutBuf,
                               size_t OutCap);

#endif /* LIBERNT_SPOOLSS_IPP_ROUTER_H */
