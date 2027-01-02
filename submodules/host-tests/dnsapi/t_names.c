/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     DnsNameCompare_W bounds safety and DnsValidateName_W conformance
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dll/win32/dnsapi/precomp.h"

static WCHAR *host_wcschr(const WCHAR *s, WCHAR ch)
{
    while (*s)
    {
        if (*s == ch) return (WCHAR *)s;
        s++;
    }
    return ch == 0 ? (WCHAR *)s : NULL;
}

static WCHAR host_towupper(WCHAR ch)
{
    return (ch >= L'a' && ch <= L'z') ? (WCHAR)(ch - L'a' + L'A') : ch;
}

#define wcschr host_wcschr
#define towupper host_towupper
#include "dll/win32/dnsapi/names.c"
#undef wcschr
#undef towupper
#include <hostcheck.h>
#include <stdlib.h>
#include <string.h>

unsigned int HostChecks, HostCheckFailures;

ULONG __cdecl DbgPrintEx(ULONG c, ULONG l, PCCH f, ...) { (void)c;(void)l;(void)f; return 0; }

HANDLE WINAPI GetProcessHeap(void) { return (HANDLE)(ULONG_PTR)1; }
LPVOID WINAPI HeapAlloc(HANDLE h, DWORD f, SIZE_T s) { (void)h; return (f & HEAP_ZERO_MEMORY) ? calloc(1, s ? s : 1) : malloc(s ? s : 1); }
BOOL WINAPI HeapFree(HANDLE h, DWORD f, LPVOID p) { (void)h;(void)f; free(p); return TRUE; }
INT WINAPI lstrlenW(LPCWSTR s) { INT n = 0; if (!s) return 0; while (s[n]) n++; return n; }
int WINAPI MultiByteToWideChar(UINT cp, DWORD fl, LPCCH s, int cb, LPWSTR d, int cch)
{
    int i, n;
    (void)cp; (void)fl;
    if (!s) return 0;
    n = (cb < 0) ? (int)strlen(s) + 1 : cb;
    if (!d || !cch) return n;
    for (i = 0; i < n && i < cch; i++) d[i] = (unsigned char)s[i];
    return i;
}

static void test_name_compare(void)
{
    /* Heap-allocated exact-size empty/dot buffers catch OOB name[-1] under ASan */
    WCHAR *empty1 = malloc(sizeof(WCHAR));
    WCHAR *empty2 = malloc(sizeof(WCHAR));
    WCHAR *dot1 = malloc(2 * sizeof(WCHAR));
    WCHAR *dot2 = malloc(2 * sizeof(WCHAR));

    HOST_CHECK(empty1 && empty2 && dot1 && dot2);
    if (!empty1 || !empty2 || !dot1 || !dot2) goto cleanup;
    empty1[0] = 0;
    empty2[0] = 0;
    dot1[0] = L'.'; dot1[1] = 0;
    dot2[0] = L'.'; dot2[1] = 0;

    HOST_CHECK(DnsNameCompare_W(empty1, empty2) == TRUE);
    HOST_CHECK(DnsNameCompare_W(empty1, dot1) == TRUE);
    HOST_CHECK(DnsNameCompare_W(dot1, dot2) == TRUE);
    HOST_CHECK(DnsNameCompare_W(NULL, NULL) == TRUE);
    HOST_CHECK(DnsNameCompare_W(NULL, empty1) == FALSE);
    HOST_CHECK(DnsNameCompare_W(L"Example.COM.", L"example.com") == TRUE);
    HOST_CHECK(DnsNameCompare_W(L"a.example.com", L"b.example.com") == FALSE);

cleanup:
    free(empty1);
    free(empty2);
    free(dot1);
    free(dot2);
}

static void test_validate_name(void)
{
    WCHAR lbl63[64], lbl64[65], second63[68], second64[69];
    int i;

    for (i = 0; i < 63; i++) lbl63[i] = L'a';
    lbl63[63] = 0;
    for (i = 0; i < 64; i++) lbl64[i] = L'a';
    lbl64[64] = 0;

    second63[0] = L'x'; second63[1] = L'.';
    memcpy(second63 + 2, lbl63, 64 * sizeof(WCHAR));
    second64[0] = L'x'; second64[1] = L'.';
    memcpy(second64 + 2, lbl64, 65 * sizeof(WCHAR));

    /* RFC 1035 label length boundaries (63 valid, 64 invalid) for both 1st and 2nd label */
    HOST_CHECK(DnsValidateName_W(lbl63, DnsNameDomain) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(lbl64, DnsNameDomain) == ERROR_INVALID_NAME);
    HOST_CHECK(DnsValidateName_W(second63, DnsNameDomain) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(second64, DnsNameDomain) == ERROR_INVALID_NAME);

    /* Control characters (0x01..0x1F and 0x7F) must return DNS_ERROR_INVALID_NAME_CHAR */
    HOST_CHECK(DnsValidateName_W(L"foo\tbar.com", DnsNameDomain) == DNS_ERROR_INVALID_NAME_CHAR);
    HOST_CHECK(DnsValidateName_W(L"foo\nbar.com", DnsNameDomain) == DNS_ERROR_INVALID_NAME_CHAR);
    HOST_CHECK(DnsValidateName_W(L"foo\x01" L"bar.com", DnsNameDomain) == DNS_ERROR_INVALID_NAME_CHAR);
    HOST_CHECK(DnsValidateName_W(L"foo\x7f" L"bar.com", DnsNameDomain) == DNS_ERROR_INVALID_NAME_CHAR);

    /* Wildcard checks */
    HOST_CHECK(DnsValidateName_W(L"*.example.com", DnsNameWildcard) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(L"*", DnsNameWildcard) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(L"*.", DnsNameWildcard) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(L"*.foo*bar.com", DnsNameWildcard) == DNS_ERROR_INVALID_NAME_CHAR);
    HOST_CHECK(DnsValidateName_W(L"*a.example.com", DnsNameWildcard) == DNS_ERROR_INVALID_NAME_CHAR);

    /* SRV record checks */
    HOST_CHECK(DnsValidateName_W(L"_http._tcp.example.com", DnsNameSrvRecord) == ERROR_SUCCESS);
    HOST_CHECK(DnsValidateName_W(L"_", DnsNameSrvRecord) == DNS_ERROR_NON_RFC_NAME);
    HOST_CHECK(DnsValidateName_W(L"_.example.com", DnsNameSrvRecord) == DNS_ERROR_NON_RFC_NAME);
    HOST_CHECK(DnsValidateName_W(L"_foo*bar.example.com", DnsNameSrvRecord) == DNS_ERROR_INVALID_NAME_CHAR);

    /* Unknown DNS_NAME_FORMAT must return ERROR_INVALID_PARAMETER */
    HOST_CHECK(DnsValidateName_W(L"example.com", (DNS_NAME_FORMAT)99) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(DnsValidateName_W(NULL, DnsNameDomain) == ERROR_INVALID_NAME);
}

int main(void)
{
    test_name_compare();
    test_validate_name();
    return HOST_CHECK_DONE();
}
