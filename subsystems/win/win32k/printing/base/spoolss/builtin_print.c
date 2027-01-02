/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Built-in Print-to-PDF and IPP Everywhere spoolss handle dispatch
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "precomp.h"
#include "pdf_writer.h"
#include "ipp_codec.h"
#include "ipp_http.h"
#include "ipp_router.h"
#include "builtin_print.h"

#define SPOOLSS_BUILTIN_MAGIC      0x50444649U
#define SPOOLSS_MAX_DOC_BYTES      262144U
#define SPOOLSS_MAX_PAGE_TEXT      4096U

typedef struct _SPOOLSS_BUILTIN_HANDLE
{
    PSPOOLSS_PRINT_PROVIDER pPrintProvider;
    HANDLE hPrinter;
    struct _SPOOLSS_CHANGE *pChange;
    DWORD Magic;
    uint32_t Kind;
    IPP_ENDPOINT Endpoint;
    WCHAR OutputFile[MAX_PATH];
    char DocName[128];
    BOOL InDoc;
    BOOL InPage;
    uint32_t PageCount;
    char PageTexts[PDF_MAX_PAGES][SPOOLSS_MAX_PAGE_TEXT];
    size_t PageLens[PDF_MAX_PAGES];
    uint8_t *RawBuf;
    size_t RawLen;
    size_t RawCap;
    uint32_t NextRequestId;
} SPOOLSS_BUILTIN_HANDLE, *PSPOOLSS_BUILTIN_HANDLE;

typedef int (WSAAPI *PFN_WSAStartup)(WORD, LPWSADATA);
typedef SOCKET (WSAAPI *PFN_socket)(int, int, int);
typedef int (WSAAPI *PFN_connect)(SOCKET, const struct sockaddr *, int);
typedef int (WSAAPI *PFN_send)(SOCKET, const char *, int, int);
typedef int (WSAAPI *PFN_recv)(SOCKET, char *, int, int);
typedef int (WSAAPI *PFN_closesocket)(SOCKET);
typedef unsigned short (WSAAPI *PFN_htons)(unsigned short);
typedef unsigned long (WSAAPI *PFN_inet_addr)(const char *);
typedef struct hostent *(WSAAPI *PFN_gethostbyname)(const char *);
typedef int (WSAAPI *PFN_setsockopt)(SOCKET, int, int, const char *, int);

static BOOL IppHttpTransact(const IPP_ENDPOINT *Ep,
                            const uint8_t *IppPayload,
                            size_t IppPayloadLen,
                            IPP_HTTP_RESPONSE *RespOut)
{
    HMODULE hWs2;
    PFN_WSAStartup pWSAStartup;
    PFN_socket pSocket;
    PFN_connect pConnect;
    PFN_send pSend;
    PFN_recv pRecv;
    PFN_closesocket pClose;
    PFN_htons pHtons;
    PFN_inet_addr pInetAddr;
    PFN_gethostbyname pGetHost;
    PFN_setsockopt pSetSockOpt;
    WSADATA Wsa;
    SOCKET Sock = INVALID_SOCKET;
    struct sockaddr_in Sa;
    unsigned long Addr;
    uint8_t *ReqBuf = NULL;
    uint8_t *RespBuf = NULL;
    uint8_t *BodyBuf = NULL;
    size_t ReqCap = IppPayloadLen + 1024U;
    size_t ReqLen;
    size_t Sent = 0U;
    size_t Recvd = 0U;
    char HostHdr[160];
    int TimeoutMs = 15000;
    BOOL Ok = FALSE;

    hWs2 = LoadLibraryW(L"ws2_32.dll");
    if (!hWs2)
        return FALSE;

    pWSAStartup = (PFN_WSAStartup)GetProcAddress(hWs2, "WSAStartup");
    pSocket = (PFN_socket)GetProcAddress(hWs2, "socket");
    pConnect = (PFN_connect)GetProcAddress(hWs2, "connect");
    pSend = (PFN_send)GetProcAddress(hWs2, "send");
    pRecv = (PFN_recv)GetProcAddress(hWs2, "recv");
    pClose = (PFN_closesocket)GetProcAddress(hWs2, "closesocket");
    pHtons = (PFN_htons)GetProcAddress(hWs2, "htons");
    pInetAddr = (PFN_inet_addr)GetProcAddress(hWs2, "inet_addr");
    pGetHost = (PFN_gethostbyname)GetProcAddress(hWs2, "gethostbyname");
    pSetSockOpt = (PFN_setsockopt)GetProcAddress(hWs2, "setsockopt");
    if (!pWSAStartup || !pSocket || !pConnect || !pSend || !pRecv || !pClose || !pHtons || !pInetAddr)
        goto Cleanup;

    if (pWSAStartup(MAKEWORD(2, 2), &Wsa) != 0)
        goto Cleanup;

    ReqBuf = (uint8_t *)DllAllocSplMem((DWORD)ReqCap);
    RespBuf = (uint8_t *)DllAllocSplMem(65536);
    BodyBuf = (uint8_t *)DllAllocSplMem(32768);
    if (!ReqBuf || !RespBuf || !BodyBuf)
        goto Cleanup;

    wsprintfA(HostHdr, "%s:%u", Ep->Host, (unsigned)Ep->Port);
    ReqLen = IppHttpBuildPostRequest(HostHdr, Ep->Path, IppPayload, IppPayloadLen, ReqBuf, ReqCap);
    if (ReqLen == 0U)
        goto Cleanup;

    ZeroMemory(&Sa, sizeof(Sa));
    Sa.sin_family = AF_INET;
    Sa.sin_port = pHtons(Ep->Port);
    Addr = pInetAddr(Ep->Host);
    if (Addr == INADDR_NONE)
    {
        struct hostent *He = pGetHost ? pGetHost(Ep->Host) : NULL;
        if (!He || !He->h_addr_list || !He->h_addr_list[0])
            goto Cleanup;
        memcpy(&Sa.sin_addr, He->h_addr_list[0], 4U);
    }
    else
    {
        Sa.sin_addr.s_addr = Addr;
    }

    Sock = pSocket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Sock == INVALID_SOCKET)
        goto Cleanup;

    if (pSetSockOpt)
    {
        pSetSockOpt(Sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&TimeoutMs, sizeof(TimeoutMs));
        pSetSockOpt(Sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&TimeoutMs, sizeof(TimeoutMs));
    }

    if (pConnect(Sock, (const struct sockaddr *)&Sa, sizeof(Sa)) != 0)
        goto Cleanup;

    while (Sent < ReqLen)
    {
        int n = pSend(Sock, (const char *)(ReqBuf + Sent), (int)(ReqLen - Sent), 0);
        if (n <= 0)
            goto Cleanup;
        Sent += (size_t)n;
    }

    while (Recvd < 65536U)
    {
        int n = pRecv(Sock, (char *)(RespBuf + Recvd), (int)(65536U - Recvd), 0);
        if (n <= 0)
            break;
        Recvd += (size_t)n;
    }

    if (Recvd > 0U && IppHttpParseResponse(RespBuf, Recvd, BodyBuf, 32768U, RespOut))
    {
        if (RespOut->HttpStatus >= 200U && RespOut->HttpStatus < 300U &&
            RespOut->IppHeader.StatusCode < 0x0100U)
        {
            Ok = TRUE;
        }
    }

Cleanup:
    if (Sock != INVALID_SOCKET && pClose)
        pClose(Sock);
    if (ReqBuf) DllFreeSplMem(ReqBuf);
    if (RespBuf) DllFreeSplMem(RespBuf);
    if (BodyBuf) DllFreeSplMem(BodyBuf);
    FreeLibrary(hWs2);
    return Ok;
}

BOOL SpoolssBuiltinIsHandle(HANDLE hPrinter)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    return (pH != NULL && pH->pPrintProvider == NULL && pH->Magic == SPOOLSS_BUILTIN_MAGIC);
}

BOOL SpoolssBuiltinOpenPrinterW(PWSTR pPrinterName, PHANDLE phPrinter)
{
    char NameA[IPP_URI_FULL_MAX];
    uint32_t Kind;
    PSPOOLSS_BUILTIN_HANDLE pH;

    if (!pPrinterName || !phPrinter)
        return FALSE;

    if (WideCharToMultiByte(CP_UTF8, 0, pPrinterName, -1, NameA, sizeof(NameA), NULL, NULL) <= 0)
        return FALSE;

    Kind = SpoolssMatchBuiltinPrinter(NameA);
    if (Kind == SPOOLSS_BUILTIN_NONE)
        return FALSE;

    pH = (PSPOOLSS_BUILTIN_HANDLE)DllAllocSplMem(sizeof(SPOOLSS_BUILTIN_HANDLE));
    if (!pH)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }

    ZeroMemory(pH, sizeof(*pH));
    pH->Magic = SPOOLSS_BUILTIN_MAGIC;
    pH->Kind = Kind;
    pH->NextRequestId = 1U;

    if (Kind == SPOOLSS_BUILTIN_IPP)
    {
        if (!IppParsePrinterUri(NameA, &pH->Endpoint))
        {
            DllFreeSplMem(pH);
            SetLastError(ERROR_INVALID_PRINTER_NAME);
            return FALSE;
        }
    }

    *phPrinter = (HANDLE)pH;
    SetLastError(ERROR_SUCCESS);
    return TRUE;
}

DWORD SpoolssBuiltinStartDocPrinterW(HANDLE hPrinter, DWORD Level, PBYTE pDocInfo)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    PDOC_INFO_1W Info;

    if (!SpoolssBuiltinIsHandle(hPrinter) || Level != 1 || !pDocInfo)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }

    Info = (PDOC_INFO_1W)pDocInfo;
    pH->InDoc = TRUE;
    pH->InPage = FALSE;
    pH->PageCount = 0U;
    pH->RawLen = 0U;
    ZeroMemory(pH->PageTexts, sizeof(pH->PageTexts));
    ZeroMemory(pH->PageLens, sizeof(pH->PageLens));

    if (Info->pDocName && Info->pDocName[0])
        WideCharToMultiByte(CP_UTF8, 0, Info->pDocName, -1, pH->DocName, sizeof(pH->DocName), NULL, NULL);
    else
        lstrcpynA(pH->DocName, "LiberNT Document", sizeof(pH->DocName));

    if (Info->pOutputFile && Info->pOutputFile[0])
        lstrcpynW(pH->OutputFile, Info->pOutputFile, MAX_PATH);
    else
        pH->OutputFile[0] = L'\0';

    SetLastError(ERROR_SUCCESS);
    return 1;
}

BOOL SpoolssBuiltinStartPagePrinter(HANDLE hPrinter)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;

    if (!SpoolssBuiltinIsHandle(hPrinter) || !pH->InDoc)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (pH->PageCount < PDF_MAX_PAGES)
    {
        pH->PageCount++;
        pH->InPage = TRUE;
    }
    return TRUE;
}

BOOL SpoolssBuiltinWritePrinter(HANDLE hPrinter, PVOID pBuf, DWORD cbBuf, PDWORD pcWritten)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    uint32_t Idx;
    size_t CopyLen;

    if (!SpoolssBuiltinIsHandle(hPrinter) || !pH->InDoc || !pBuf || !pcWritten)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    *pcWritten = 0;
    if (cbBuf == 0)
        return TRUE;

    if (!pH->RawBuf)
    {
        pH->RawCap = SPOOLSS_MAX_DOC_BYTES;
        pH->RawBuf = (uint8_t *)DllAllocSplMem((DWORD)pH->RawCap);
        if (!pH->RawBuf)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return FALSE;
        }
    }

    if (pH->RawLen + cbBuf > pH->RawCap)
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    memcpy(pH->RawBuf + pH->RawLen, pBuf, cbBuf);
    pH->RawLen += cbBuf;

    if (pH->PageCount == 0U)
        pH->PageCount = 1U;
    Idx = pH->PageCount - 1U;
    if (Idx < PDF_MAX_PAGES)
    {
        size_t Avail = (SPOOLSS_MAX_PAGE_TEXT - 1U) - pH->PageLens[Idx];
        CopyLen = (cbBuf < Avail) ? (size_t)cbBuf : Avail;
        if (CopyLen > 0U)
        {
            memcpy(pH->PageTexts[Idx] + pH->PageLens[Idx], pBuf, CopyLen);
            pH->PageLens[Idx] += CopyLen;
            pH->PageTexts[Idx][pH->PageLens[Idx]] = '\0';
        }
    }

    *pcWritten = cbBuf;
    return TRUE;
}

BOOL SpoolssBuiltinEndPagePrinter(HANDLE hPrinter)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    if (!SpoolssBuiltinIsHandle(hPrinter) || !pH->InDoc)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    pH->InPage = FALSE;
    return TRUE;
}

BOOL SpoolssBuiltinEndDocPrinter(HANDLE hPrinter)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    uint8_t *PdfBuf = NULL;
    size_t PdfLen = 0U;
    uint32_t ObjCount = 0U;
    BOOL Ok = FALSE;

    if (!SpoolssBuiltinIsHandle(hPrinter) || !pH->InDoc)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    pH->InDoc = FALSE;

    if (pH->RawBuf && pH->RawLen >= 9U && memcmp(pH->RawBuf, "%PDF-1.4\n", 9U) == 0)
    {
        PdfBuf = pH->RawBuf;
        PdfLen = pH->RawLen;
    }
    else
    {
        PDF_PAGE_SPEC Specs[PDF_MAX_PAGES];
        uint32_t Pages = (pH->PageCount > 0U) ? pH->PageCount : 1U;
        uint32_t i;

        if (Pages > PDF_MAX_PAGES)
            Pages = PDF_MAX_PAGES;
        for (i = 0; i < Pages; ++i)
        {
            Specs[i].WidthPt = 612U;
            Specs[i].HeightPt = 792U;
            Specs[i].Text = pH->PageTexts[i];
        }
        PdfBuf = (uint8_t *)DllAllocSplMem(SPOOLSS_MAX_DOC_BYTES);
        if (!PdfBuf)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return FALSE;
        }
        PdfLen = PdfGenerateDocument(Specs, Pages, PdfBuf, SPOOLSS_MAX_DOC_BYTES);
        if (PdfLen == 0U || !PdfValidateStructure(PdfBuf, PdfLen, &ObjCount))
        {
            DllFreeSplMem(PdfBuf);
            SetLastError(ERROR_PRINT_CANCELLED);
            return FALSE;
        }
    }

    if (pH->Kind == SPOOLSS_BUILTIN_PDF)
    {
        if (pH->OutputFile[0] != L'\0')
        {
            HANDLE hFile = CreateFileW(pH->OutputFile, GENERIC_WRITE, 0, NULL,
                                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (hFile != INVALID_HANDLE_VALUE)
            {
                DWORD Written = 0;
                Ok = WriteFile(hFile, PdfBuf, (DWORD)PdfLen, &Written, NULL) && (Written == (DWORD)PdfLen);
                CloseHandle(hFile);
            }
        }
    }
    else if (pH->Kind == SPOOLSS_BUILTIN_IPP)
    {
        uint8_t ValReq[1024];
        size_t ValLen;
        IPP_HTTP_RESPONSE Resp;

        ValLen = IppEncodeRequest(IPP_OP_VALIDATE_JOB, pH->NextRequestId++,
                                  pH->Endpoint.PrinterUri, pH->DocName,
                                  "application/pdf", ValReq, sizeof(ValReq));
        if (ValLen > 0U && IppHttpTransact(&pH->Endpoint, ValReq, ValLen, &Resp))
        {
            uint8_t *JobBuf = (uint8_t *)DllAllocSplMem((DWORD)(PdfLen + 2048U));
            if (JobBuf)
            {
                size_t JobLen = IppBuildPrintJobPayload(pH->NextRequestId++,
                                                        pH->Endpoint.PrinterUri,
                                                        pH->DocName,
                                                        "application/pdf",
                                                        PdfBuf,
                                                        PdfLen,
                                                        JobBuf,
                                                        PdfLen + 2048U);
                if (JobLen > 0U)
                    Ok = IppHttpTransact(&pH->Endpoint, JobBuf, JobLen, &Resp);
                DllFreeSplMem(JobBuf);
            }
        }
    }

    if (PdfBuf && PdfBuf != pH->RawBuf)
        DllFreeSplMem(PdfBuf);
    return Ok;
}

BOOL SpoolssBuiltinClosePrinter(HANDLE hPrinter)
{
    PSPOOLSS_BUILTIN_HANDLE pH = (PSPOOLSS_BUILTIN_HANDLE)hPrinter;
    if (!SpoolssBuiltinIsHandle(hPrinter))
        return FALSE;
    if (pH->RawBuf)
        DllFreeSplMem(pH->RawBuf);
    pH->Magic = 0U;
    DllFreeSplMem(pH);
    return TRUE;
}
