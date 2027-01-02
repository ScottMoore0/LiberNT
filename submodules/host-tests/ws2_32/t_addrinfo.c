/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     GetAddrInfoW canonical name buffer sizing, IPv6 AI_CANONNAME, AI_NUMERICSERV, and NULL result guard
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define fd_set HostFdSet
#define select HostSelect
#define timeval HostTimeval
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef fd_set
#undef select
#undef timeval

extern int inet_pton(int af, const char *src, void *dst);
#define LINUX_AF_INET 2
#define LINUX_AF_INET6 10

#include <ws2_32.h>

static size_t host_wcslen(const WCHAR *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

static int host_wcscmp(const WCHAR *a, const WCHAR *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (int)*a - (int)*b;
}

#define wcslen host_wcslen
#include "dll/win32/ws2_32/src/addrinfo.c"
#undef wcslen
#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

HANDLE WsSockHeap = (HANDLE)(ULONG_PTR)1;
static WSPROCESS g_ws_process;
PWSPROCESS CurrentWsProcess = &g_ws_process;
static DWORD g_last_error = 0;
static int g_fail_alloc_after = -1;
static int g_getservbyname_calls = 0;
static int g_alloc_balance = 0;

VOID WINAPI SetLastError(DWORD err) { g_last_error = err; }
DWORD WINAPI GetLastError(void) { return g_last_error; }
ULONG __cdecl DbgPrintEx(ULONG c, ULONG l, PCCH f, ...) { (void)c;(void)l;(void)f; return 0; }
u_short WSAAPI htons(u_short h) { return (u_short)((h >> 8) | (h << 8)); }
u_long WSAAPI htonl(u_long h) { return __builtin_bswap32(h); }
u_short WSAAPI ntohs(u_short n) { return (u_short)((n >> 8) | (n << 8)); }
INT WSAAPI WsSlowProlog(VOID) { return ERROR_SUCCESS; }

LPVOID WINAPI HeapAlloc(HANDLE h, DWORD f, SIZE_T s)
{
    void *p;
    (void)h;
    if (g_fail_alloc_after == 0) return NULL;
    if (g_fail_alloc_after > 0) g_fail_alloc_after--;
    p = (f & HEAP_ZERO_MEMORY) ? calloc(1, s ? s : 1) : malloc(s ? s : 1);
    if (p) g_alloc_balance++;
    return p;
}

BOOL WINAPI HeapFree(HANDLE h, DWORD f, LPVOID p)
{
    (void)h; (void)f;
    if (p)
    {
        g_alloc_balance--;
        free(p);
    }
    return TRUE;
}

int WINAPI WideCharToMultiByte(UINT cp, DWORD fl, LPCWCH src, int cch, LPSTR dst, int cb, LPCCH dc, LPBOOL udc)
{
    int i = 0;
    (void)cp;(void)fl;(void)dc;(void)udc;
    if (!src) return 0;
    while ((cch < 0 ? src[i] != 0 : i < cch) && i + 1 < cb)
    {
        if (dst) dst[i] = (char)src[i];
        i++;
    }
    if (dst && cb > 0) dst[i] = '\0';
    return i + 1;
}

int WINAPI MultiByteToWideChar(UINT cp, DWORD fl, LPCCH src, int cb, LPWSTR dst, int cch)
{
    int i = 0;
    (void)cp;(void)fl;
    if (!src) return 0;
    while ((cb < 0 ? src[i] != 0 : i < cb) && i + 1 < cch)
    {
        if (dst) dst[i] = (unsigned char)src[i];
        i++;
    }
    if (dst && cch > 0) dst[i] = 0;
    return i + 1;
}

static struct servent g_http_serv = { .s_name = "http", .s_aliases = NULL, .s_proto = "tcp", .s_port = 0x5000 };
struct servent *WSAAPI getservbyname(const char *name, const char *proto)
{
    (void)proto;
    g_getservbyname_calls++;
    if (name && strcmp(name, "http") == 0)
        return &g_http_serv;
    return NULL;
}

NTSTATUS NTAPI RtlIpv4StringToAddressW(PCWSTR s, BOOLEAN strict, PCWSTR *term, IN_ADDR *addr)
{
    char ascii[64];
    size_t i;
    (void)strict;
    if (!s || !addr) return STATUS_INVALID_PARAMETER;
    for (i = 0; s[i] && i < sizeof(ascii) - 1; i++)
    {
        if (s[i] > 127) return STATUS_INVALID_PARAMETER;
        ascii[i] = (char)s[i];
    }
    ascii[i] = '\0';
    if (inet_pton(LINUX_AF_INET, ascii, addr) == 1)
    {
        if (term) *term = s + i;
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}

NTSTATUS NTAPI RtlIpv6StringToAddressExW(PCWSTR s, IN6_ADDR *addr, PULONG scope, PUSHORT port)
{
    char ascii[64];
    size_t i;
    if (!s || !addr) return STATUS_INVALID_PARAMETER;
    if (scope) *scope = 0;
    if (port) *port = 0;
    for (i = 0; s[i] && i < sizeof(ascii) - 1; i++)
    {
        if (s[i] > 127) return STATUS_INVALID_PARAMETER;
        ascii[i] = (char)s[i];
    }
    ascii[i] = '\0';
    return inet_pton(LINUX_AF_INET6, ascii, addr) == 1 ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
}

INT WSAAPI WSAAddressToStringW(LPSOCKADDR sa, DWORD salen, LPWSAPROTOCOL_INFOW pi, LPWSTR buf, LPDWORD buflen)
{
    const WCHAR *out = NULL;
    size_t i;
    (void)salen; (void)pi;
    if (!sa || !buf || !buflen) return SOCKET_ERROR;
    if (sa->sa_family == AF_INET) out = L"127.0.0.1";
    else if (sa->sa_family == AF_INET6) out = L"::1";
    else return SOCKET_ERROR;
    for (i = 0; out[i] && i + 1 < *buflen; i++) buf[i] = out[i];
    buf[i] = 0;
    *buflen = (DWORD)(i + 1);
    return 0;
}

INT WSAAPI WSALookupServiceBeginW(LPWSAQUERYSETW q, DWORD f, LPHANDLE h) { (void)q;(void)f;(void)h; return SOCKET_ERROR; }
INT WSAAPI WSALookupServiceNextW(HANDLE h, DWORD f, LPDWORD l, LPWSAQUERYSETW q) { (void)h;(void)f;(void)l;(void)q; return SOCKET_ERROR; }
INT WSAAPI WSALookupServiceEnd(HANDLE h) { (void)h; return 0; }
int WSAAPI WSAIoctl(SOCKET s, DWORD c, LPVOID ib, DWORD ic, LPVOID ob, DWORD oc, LPDWORD br, LPWSAOVERLAPPED ov, LPWSAOVERLAPPED_COMPLETION_ROUTINE cr) { (void)s;(void)c;(void)ib;(void)ic;(void)ob;(void)oc;(void)br;(void)ov;(void)cr; return SOCKET_ERROR; }
SOCKET WSAAPI socket(int af, int t, int p) { (void)af;(void)t;(void)p; return INVALID_SOCKET; }
int WSAAPI closesocket(SOCKET s) { (void)s; return 0; }
char *WSAAPI inet_ntoa(struct in_addr in) { (void)in; return "127.0.0.1"; }
struct servent *WSAAPI getservbyport(int p, const char *pr) { (void)p;(void)pr; return NULL; }
int WSAAPI gethostname(char *n, int l) { (void)n;(void)l; return -1; }
int __cdecl _snwprintf(wchar_t *b, size_t n, const wchar_t *f, ...) { (void)b;(void)n;(void)f; return 0; }
INT WINAPI lstrlenW(LPCWSTR s) { return (INT)host_wcslen(s); }
LPWSTR WSAAPI UnicodeDupFromAnsi(IN LPCSTR Ansi) { (void)Ansi; return NULL; }
LPSTR WSAAPI AnsiDupFromUnicode(IN LPCWSTR Unicode) { (void)Unicode; return NULL; }
int WINAPIV wsprintfW(LPWSTR b, LPCWSTR f, ...) { (void)b;(void)f; return 0; }

static void test_addrinfo(void)
{
    ADDRINFOW hints;
    PADDRINFOW res = NULL;
    INT rc;

    /* 1. NULL pptResult returns WSAEFAULT without crashing */
    memset(&hints, 0, sizeof(hints));
    g_last_error = 0;
    rc = GetAddrInfoW(L"127.0.0.1", L"80", &hints, NULL);
    HOST_CHECK(rc == WSAEFAULT && g_last_error == WSAEFAULT);

    /* 2. AI_NUMERICSERV rejects non-numeric service name with EAI_NONAME without calling getservbyname */
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
    g_getservbyname_calls = 0;
    res = NULL;
    rc = GetAddrInfoW(L"127.0.0.1", L"http", &hints, &res);
    HOST_CHECK(rc == EAI_NONAME && res == NULL && g_getservbyname_calls == 0);

    /* Numeric service with AI_NUMERICSERV still succeeds */
    rc = GetAddrInfoW(L"127.0.0.1", L"443", &hints, &res);
    HOST_CHECK(rc == 0 && res != NULL);
    if (res)
    {
        HOST_CHECK(ntohs(((SOCKADDR_IN *)res->ai_addr)->sin_port) == 443);
        FreeAddrInfoW(res);
        res = NULL;
    }

    /* 3. IPv4 numeric host with AI_CANONNAME allocates full NUL-terminated WCHAR string (ASan checks exact bounds!) */
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_flags = AI_NUMERICHOST | AI_CANONNAME;
    rc = GetAddrInfoW(L"127.0.0.1", L"80", &hints, &res);
    HOST_CHECK(rc == 0 && res != NULL);
    if (res)
    {
        HOST_CHECK(res->ai_canonname != NULL);
        if (res->ai_canonname)
            HOST_CHECK(host_wcscmp(res->ai_canonname, L"127.0.0.1") == 0);
        FreeAddrInfoW(res);
        res = NULL;
    }

    /* 4. IPv6 numeric host with AI_CANONNAME populates full NUL-terminated ai_canonname */
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET6;
    hints.ai_flags = AI_NUMERICHOST | AI_CANONNAME;
    rc = GetAddrInfoW(L"::1", L"80", &hints, &res);
    HOST_CHECK(rc == 0 && res != NULL);
    if (res)
    {
        HOST_CHECK(res->ai_canonname != NULL);
        if (res->ai_canonname)
            HOST_CHECK(host_wcscmp(res->ai_canonname, L"::1") == 0);
        FreeAddrInfoW(res);
        res = NULL;
    }

    /* 5. Allocation failure on ai_canonname returns EAI_MEMORY and frees ADDRINFOW cleanly (zero leaks) */
    g_alloc_balance = 0;
    g_fail_alloc_after = 2; /* 0: ADDRINFOW, 1: SOCKADDR_IN6, 2: ai_canonname -> fail */
    rc = GetAddrInfoW(L"::1", L"80", &hints, &res);
    g_fail_alloc_after = -1;
    HOST_CHECK(rc == EAI_MEMORY && res == NULL && g_alloc_balance == 0);
}

int main(void)
{
    test_addrinfo();
    return HOST_CHECK_DONE();
}
