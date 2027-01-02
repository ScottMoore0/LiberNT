/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WinHttpCrackUrl IPv6/query/fragment parsing and WinHttpCreateUrl escaping/scheme checks
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define WIN32_NO_STATUS
#define WIN32_LEAN_AND_MEAN
#define _WINCON_
#define _WINCON_H
#include <winsock2.h>
#include <windef.h>
#undef WIN32_NO_STATUS
#include <winbase.h>
#include <winhttp.h>

static DWORD g_last_error = 0;

static int host_wcsnicmp(const WCHAR *a, const WCHAR *b, size_t n)
{
    while (n && *a && *b)
    {
        WCHAR ca = (*a >= L'A' && *a <= L'Z') ? (*a + 32) : *a;
        WCHAR cb = (*b >= L'A' && *b <= L'Z') ? (*b + 32) : *b;
        if (ca != cb) return (int)ca - (int)cb;
        a++; b++; n--;
    }
    if (!n) return 0;
    return (int)*a - (int)*b;
}

#define wcsnicmp host_wcsnicmp
#define _wcsnicmp host_wcsnicmp

#include "dll/win32/winhttp/url.c"

#undef wcsnicmp
#undef _wcsnicmp

#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

VOID WINAPI SetLastError(DWORD err) { g_last_error = err; }
DWORD WINAPI GetLastError(void) { return g_last_error; }
INT WINAPI lstrlenW(LPCWSTR s) { INT n = 0; if (!s) return 0; while (s[n]) n++; return n; }

static void check_crack(const WCHAR *url, const WCHAR *exp_host, INTERNET_PORT exp_port,
                        const WCHAR *exp_path, const WCHAR *exp_extra)
{
    URL_COMPONENTSW uc;
    WCHAR scheme[32], host[128], path[128], extra[128];
    BOOL ok;

    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszScheme = scheme; uc.dwSchemeLength = ARRAY_SIZE(scheme);
    uc.lpszHostName = host; uc.dwHostNameLength = ARRAY_SIZE(host);
    uc.lpszUrlPath = path; uc.dwUrlPathLength = ARRAY_SIZE(path);
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = ARRAY_SIZE(extra);

    g_last_error = 0;
    ok = WinHttpCrackUrl(url, 0, 0, &uc);
    HOST_CHECK(ok == TRUE);
    if (!ok) return;
    HOST_CHECK(wcscmp(host, exp_host) == 0);
    HOST_CHECK(uc.nPort == exp_port);
    HOST_CHECK(wcscmp(path, exp_path) == 0);
    HOST_CHECK(wcscmp(extra, exp_extra) == 0);
}

static void check_crack_fail(const WCHAR *url, DWORD exp_err)
{
    URL_COMPONENTSW uc;
    WCHAR scheme[32], host[128], path[128], extra[128];
    BOOL ok;

    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszScheme = scheme; uc.dwSchemeLength = ARRAY_SIZE(scheme);
    uc.lpszHostName = host; uc.dwHostNameLength = ARRAY_SIZE(host);
    uc.lpszUrlPath = path; uc.dwUrlPathLength = ARRAY_SIZE(path);
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = ARRAY_SIZE(extra);

    g_last_error = 0;
    ok = WinHttpCrackUrl(url, 0, 0, &uc);
    HOST_CHECK(ok == FALSE && g_last_error == exp_err);
}

static void test_crack_url(void)
{
    /* IPv6 literal hosts with/without ports, paths, and queries */
    check_crack(L"http://[::1]:8080/path?q=1", L"[::1]", 8080, L"/path", L"?q=1");
    check_crack(L"http://[::1]/path", L"[::1]", 80, L"/path", L"");
    check_crack(L"http://[::1]", L"[::1]", 80, L"", L"");
    check_crack(L"https://[2001:db8::1]:8443/a/b", L"[2001:db8::1]", 8443, L"/a/b", L"");
    check_crack(L"http://[::1]:/x", L"[::1]", 80, L"/x", L"");

    /* Malformed bracketed IPv6 URLs must fail */
    check_crack_fail(L"http://[::1/path", ERROR_WINHTTP_INVALID_URL);
    check_crack_fail(L"http://[::1]junk/path", ERROR_WINHTTP_INVALID_URL);

    /* Query and fragment without leading slash, and fragment after path */
    check_crack(L"http://example.com?a=1&b=2", L"example.com", 80, L"", L"?a=1&b=2");
    check_crack(L"http://example.com?a=1:2", L"example.com", 80, L"", L"?a=1:2");
    check_crack(L"http://example.com#frag", L"example.com", 80, L"", L"#frag");
    check_crack(L"http://example.com/path#frag", L"example.com", 80, L"/path", L"#frag");
    check_crack(L"http://example.com/path?q=1#frag", L"example.com", 80, L"/path", L"?q=1#frag");

    /* Fragment/query folded into path when extra buffer is not requested */
    {
        URL_COMPONENTSW uc;
        WCHAR host[64], path[64];
        memset(&uc, 0, sizeof(uc));
        uc.dwStructSize = sizeof(uc);
        uc.lpszHostName = host; uc.dwHostNameLength = ARRAY_SIZE(host);
        uc.lpszUrlPath = path; uc.dwUrlPathLength = ARRAY_SIZE(path);
        HOST_CHECK(WinHttpCrackUrl(L"http://example.com?k=v", 0, 0, &uc) == TRUE);
        HOST_CHECK(wcscmp(host, L"example.com") == 0);
        HOST_CHECK(wcscmp(path, L"?k=v") == 0);
    }
}

static void test_create_url(void)
{
    URL_COMPONENTSW uc;
    WCHAR exact_buf[29];
    WCHAR big_buf[128];
    DWORD req;

    /* Case-insensitive HTTP scheme omits :80, and ICU_ESCAPE with dwUrlPathLength==0 computes full escaped length */
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszScheme = L"HTTP";
    uc.lpszHostName = L"example.com";
    uc.nPort = 80;
    uc.lpszUrlPath = L"/a b c";

    /* Size query must return 29 (28 chars + NUL) */
    req = 0;
    HOST_CHECK(WinHttpCreateUrl(&uc, ICU_ESCAPE, NULL, &req) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INSUFFICIENT_BUFFER && req == 29);

    /* Buffer of exact length 28 (missing room for NUL) must fail instead of writing OOB */
    req = 28;
    HOST_CHECK(WinHttpCreateUrl(&uc, ICU_ESCAPE, exact_buf, &req) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INSUFFICIENT_BUFFER && req == 29);

    /* Exact buffer of 29 WCHARs succeeds without ASan overflow */
    req = 29;
    HOST_CHECK(WinHttpCreateUrl(&uc, ICU_ESCAPE, exact_buf, &req) == TRUE);
    HOST_CHECK(req == 28);
    HOST_CHECK(wcscmp(exact_buf, L"HTTP://example.com/a%20b%20c") == 0);

    /* Prefix scheme L"htt" must NOT match L"http" (keeps :80) */
    uc.lpszScheme = L"htt";
    uc.dwSchemeLength = 3;
    req = ARRAY_SIZE(big_buf);
    HOST_CHECK(WinHttpCreateUrl(&uc, 0, big_buf, &req) == TRUE);
    HOST_CHECK(wcscmp(big_buf, L"htt://example.com:80/a b c") == 0);

    /* Uppercase HTTPS omits :443 */
    uc.lpszScheme = L"HTTPS";
    uc.dwSchemeLength = 5;
    uc.nPort = 443;
    uc.lpszUrlPath = L"/ok";
    req = ARRAY_SIZE(big_buf);
    HOST_CHECK(WinHttpCreateUrl(&uc, 0, big_buf, &req) == TRUE);
    HOST_CHECK(wcscmp(big_buf, L"HTTPS://example.com/ok") == 0);
}

int main(void)
{
    test_crack_url();
    test_create_url();
    return HOST_CHECK_DONE();
}
