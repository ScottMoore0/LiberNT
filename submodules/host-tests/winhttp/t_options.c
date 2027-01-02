/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WinHttpSetOption validation for decompression, HTTP/2-3 protocol, and TLS flags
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
#define SECURITY_WIN32
#include <sspi.h>
#include <schannel.h>
#include <winhttp.h>

static DWORD g_last_error = 0;

static WCHAR *host_wgetenv(const WCHAR *name) { (void)name; return NULL; }
static WCHAR *host_wcslwr(WCHAR *s) { return s; }
#define _wgetenv host_wgetenv
#define _wcslwr host_wcslwr
#define wcslwr host_wcslwr

static int host_wcsicmp(const WCHAR *a, const WCHAR *b)
{
    while (*a && *b)
    {
        WCHAR ca = (*a >= L'A' && *a <= L'Z') ? (*a + 32) : *a;
        WCHAR cb = (*b >= L'A' && *b <= L'Z') ? (*b + 32) : *b;
        if (ca != cb) return (int)ca - (int)cb;
        a++; b++;
    }
    return (int)*a - (int)*b;
}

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

#define wcsicmp host_wcsicmp
#define wcsnicmp host_wcsnicmp
#define _wcsicmp host_wcsicmp
#define _wcsnicmp host_wcsnicmp

#include "dll/win32/winhttp/session.c"

#undef wcsicmp
#undef wcsnicmp
#undef _wcsicmp
#undef _wcsnicmp

#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

VOID WINAPI SetLastError(DWORD err) { g_last_error = err; }
DWORD WINAPI GetLastError(void) { return g_last_error; }
VOID WINAPI EnterCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
VOID WINAPI LeaveCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
VOID WINAPI InitializeCriticalSection(CRITICAL_SECTION *cs) { memset(cs, 0, sizeof(*cs)); }
VOID WINAPI DeleteCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
INT WINAPI lstrlenW(LPCWSTR s) { INT n = 0; if (!s) return 0; while (s[n]) n++; return n; }
BOOL WINAPI SetEvent(HANDLE h) { (void)h; return TRUE; }
HLOCAL WINAPI LocalAlloc(UINT f, SIZE_T sz) { (void)f; return calloc(1, sz ? sz : 1); }
BOOL WINAPI CertFreeCertificateContext(PCCERT_CONTEXT c) { (void)c; return TRUE; }
PCCERT_CONTEXT WINAPI CertDuplicateCertificateContext(PCCERT_CONTEXT c) { return c; }
BOOL WINAPI CertGetCertificateChain(HCERTCHAINENGINE e, PCCERT_CONTEXT c, LPFILETIME t, HCERTSTORE s, PCERT_CHAIN_PARA p, DWORD f, LPVOID r, PCCERT_CHAIN_CONTEXT *o) { (void)e;(void)c;(void)t;(void)s;(void)p;(void)f;(void)r;(void)o; return FALSE; }
DWORD WINAPI CertNameToStrW(DWORD e, PCERT_NAME_BLOB n, DWORD s, LPWSTR b, DWORD c) { (void)e;(void)n;(void)s;(void)b;(void)c; return 0; }
PCCRYPT_OID_INFO WINAPI CryptFindOIDInfo(DWORD k, void *p, DWORD g) { (void)k;(void)p;(void)g; return NULL; }
SECURITY_STATUS WINAPI FreeCredentialsHandle(PCredHandle h) { (void)h; return 0; }
SECURITY_STATUS WINAPI QueryContextAttributesW(PCtxtHandle h, ULONG a, void *b) { (void)h;(void)a;(void)b; return 0; }
BOOL WINAPI WinHttpCreateUrl(LPURL_COMPONENTSW u, DWORD f, LPWSTR b, LPDWORD l) { (void)u;(void)f;(void)b;(void)l; return FALSE; }
void destroy_authinfo(struct authinfo *a) { (void)a; }
void destroy_cookies(struct session *s) { (void)s; }
void destroy_data_stream(struct data_stream *s) { (void)s; }
int netconn_get_cipher_strength(struct netconn *n) { (void)n; return 0; }
void release_object(struct object_header *h) { (void)h; }
void stop_queue(struct queue *q) { (void)q; }
int ros_dbg_log(enum __wine_debug_class c, struct __wine_debug_channel *ch, const char *f, const char *fn, int ln, const char *fmt, ...) { (void)c;(void)ch;(void)f;(void)fn;(void)ln;(void)fmt; return 0; }

static void test_session_options(void)
{
    struct session sess;
    DWORD val;

    memset(&sess, 0, sizeof(sess));
    sess.secure_protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    sess.hdr.decompression = WINHTTP_DECOMPRESSION_FLAG_GZIP;

    /* 1. WINHTTP_OPTION_SECURE_PROTOCOLS: valid SSL2..TLS1.3 flags succeed, invalid bits fail with ERROR_INVALID_PARAMETER */
    val = 0;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_SECURE_PROTOCOLS, &val, sizeof(val)) == TRUE);
    HOST_CHECK(sess.secure_protocols == 0);

    val = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_SECURE_PROTOCOLS, &val, sizeof(val)) == TRUE);
    HOST_CHECK(sess.secure_protocols == val);

    val = WINHTTP_FLAG_SECURE_PROTOCOL_ALL | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 |
          WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_SECURE_PROTOCOLS, &val, sizeof(val)) == TRUE);

    val = 0x4000;
    g_last_error = 0x1234;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_SECURE_PROTOCOLS, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
    HOST_CHECK(sess.secure_protocols != 0x4000);

    val = 0x1000;
    g_last_error = 0x1234;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_SECURE_PROTOCOLS, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);

    /* 2. WINHTTP_OPTION_DECOMPRESSION: unknown bit must set ERROR_INVALID_PARAMETER and preserve old value */
    val = WINHTTP_DECOMPRESSION_FLAG_ALL;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_DECOMPRESSION, &val, sizeof(val)) == TRUE);
    HOST_CHECK(sess.hdr.decompression == WINHTTP_DECOMPRESSION_FLAG_ALL);

    val = 0x100;
    g_last_error = 0x1234;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_DECOMPRESSION, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
    HOST_CHECK(sess.hdr.decompression == WINHTTP_DECOMPRESSION_FLAG_ALL);

    /* 3. WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL: 0..3 succeed, 4/0x100 fail with ERROR_INVALID_PARAMETER */
    for (val = 0; val <= 3; val++)
    {
        HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &val, sizeof(val)) == TRUE);
    }
    val = 4;
    g_last_error = 0x1234;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);

    val = 0x100;
    g_last_error = 0x1234;
    HOST_CHECK(session_set_option(&sess.hdr, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
}

static void test_request_options(void)
{
    struct request req;
    DWORD val;

    memset(&req, 0, sizeof(req));
    req.hdr.decompression = WINHTTP_DECOMPRESSION_FLAG_GZIP;

    /* 1. Request WINHTTP_OPTION_DECOMPRESSION invalid bit sets ERROR_INVALID_PARAMETER */
    val = WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
    HOST_CHECK(request_set_option(&req.hdr, WINHTTP_OPTION_DECOMPRESSION, &val, sizeof(val)) == TRUE);
    HOST_CHECK(req.hdr.decompression == WINHTTP_DECOMPRESSION_FLAG_DEFLATE);

    val = 0x4;
    g_last_error = 0x1234;
    HOST_CHECK(request_set_option(&req.hdr, WINHTTP_OPTION_DECOMPRESSION, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
    HOST_CHECK(req.hdr.decompression == WINHTTP_DECOMPRESSION_FLAG_DEFLATE);

    /* 2. Request WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL validates WINHTTP_PROTOCOL_MASK */
    for (val = 0; val <= 3; val++)
    {
        HOST_CHECK(request_set_option(&req.hdr, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &val, sizeof(val)) == TRUE);
    }
    val = 4;
    g_last_error = 0x1234;
    HOST_CHECK(request_set_option(&req.hdr, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &val, sizeof(val)) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
}

int main(void)
{
    test_session_options();
    test_request_options();
    return HOST_CHECK_DONE();
}
