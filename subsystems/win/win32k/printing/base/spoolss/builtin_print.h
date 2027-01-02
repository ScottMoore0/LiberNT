/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Built-in Print-to-PDF and IPP Everywhere spoolss handle dispatch
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_SPOOLSS_BUILTIN_PRINT_H
#define LIBERNT_SPOOLSS_BUILTIN_PRINT_H

BOOL SpoolssBuiltinOpenPrinterW(PWSTR pPrinterName, PHANDLE phPrinter);
BOOL SpoolssBuiltinIsHandle(HANDLE hPrinter);
DWORD SpoolssBuiltinStartDocPrinterW(HANDLE hPrinter, DWORD Level, PBYTE pDocInfo);
BOOL SpoolssBuiltinStartPagePrinter(HANDLE hPrinter);
BOOL SpoolssBuiltinWritePrinter(HANDLE hPrinter, PVOID pBuf, DWORD cbBuf, PDWORD pcWritten);
BOOL SpoolssBuiltinEndPagePrinter(HANDLE hPrinter);
BOOL SpoolssBuiltinEndDocPrinter(HANDLE hPrinter);
BOOL SpoolssBuiltinClosePrinter(HANDLE hPrinter);

#endif /* LIBERNT_SPOOLSS_BUILTIN_PRINT_H */
