/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     TLS Subject Alternative Name wildcard and IPv6 matching conformance
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

extern int inet_pton(int af, const char *src, void *dst);
#define LINUX_AF_INET 2
#define LINUX_AF_INET6 10

#define WIN32_NO_STATUS
#include <windef.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <winbase.h>
#define CERT_CHAIN_PARA_HAS_EXTRA_FIELDS
#define CERT_REVOCATION_PARA_HAS_EXTRA_FIELDS
#include <wincrypt.h>
#include <inaddr.h>
#ifndef s6_addr
typedef struct in6_addr { union { UCHAR Byte[16]; USHORT Word[8]; } u; } IN6_ADDR, *PIN6_ADDR, *LPIN6_ADDR;
#define s6_addr u.Byte
#define _IN6ADDR_
#endif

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

#include "dll/win32/crypt32/chain.c"

#undef wcsicmp
#undef wcsnicmp
#undef _wcsicmp
#undef _wcsnicmp

#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

/* Minimal Win32/RTL stubs for match_dns_to_subject_alt_name */
static CERT_ALT_NAME_INFO *g_decoded_san = NULL;
static int g_decode_fail = 0;

BOOL WINAPI CryptDecodeObjectEx(DWORD enc, LPCSTR stype, const BYTE *pb, DWORD cb,
                                DWORD flags, PCRYPT_DECODE_PARA para, void *pvOut, DWORD *pcbOut)
{
    (void)enc; (void)stype; (void)pb; (void)cb; (void)flags; (void)para;
    if (g_decode_fail || !g_decoded_san)
        return FALSE;
    CERT_ALT_NAME_INFO *copy = malloc(sizeof(*copy));
    if (!copy) return FALSE;
    *copy = *g_decoded_san;
    *(void **)pvOut = copy;
    if (pcbOut) *pcbOut = sizeof(*copy);
    return TRUE;
}

HLOCAL WINAPI LocalFree(HLOCAL h) { free(h); return NULL; }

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

NTSTATUS NTAPI RtlIpv6StringToAddressW(PCWSTR s, PCWSTR *term, IN6_ADDR *addr)
{
    char ascii[64];
    size_t i;
    if (!s || !addr) return STATUS_INVALID_PARAMETER;
    for (i = 0; s[i] && i < sizeof(ascii) - 1; i++)
    {
        if (s[i] > 127) return STATUS_INVALID_PARAMETER;
        ascii[i] = (char)s[i];
    }
    ascii[i] = '\0';
    if (inet_pton(LINUX_AF_INET6, ascii, addr) == 1)
    {
        if (term) *term = s + i;
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}

static BOOL run_dns_san(LPCWSTR san_dns, LPCWSTR server_name)
{
    CERT_ALT_NAME_ENTRY entry;
    CERT_ALT_NAME_INFO info;
    CERT_EXTENSION ext;
    BYTE dummy = 0;

    memset(&entry, 0, sizeof(entry));
    entry.dwAltNameChoice = CERT_ALT_NAME_DNS_NAME;
    entry.pwszDNSName = (LPWSTR)san_dns;
    info.cAltEntry = 1;
    info.rgAltEntry = &entry;
    g_decoded_san = &info;
    g_decode_fail = 0;

    memset(&ext, 0, sizeof(ext));
    ext.Value.cbData = 1;
    ext.Value.pbData = &dummy;
    return match_dns_to_subject_alt_name(&ext, server_name);
}

static BOOL run_ip_san(const BYTE *ip, DWORD ip_len, LPCWSTR server_name)
{
    CERT_ALT_NAME_ENTRY entry;
    CERT_ALT_NAME_INFO info;
    CERT_EXTENSION ext;
    BYTE dummy = 0;

    memset(&entry, 0, sizeof(entry));
    entry.dwAltNameChoice = CERT_ALT_NAME_IP_ADDRESS;
    entry.IPAddress.cbData = ip_len;
    entry.IPAddress.pbData = (BYTE *)ip;
    info.cAltEntry = 1;
    info.rgAltEntry = &entry;
    g_decoded_san = &info;
    g_decode_fail = 0;

    memset(&ext, 0, sizeof(ext));
    ext.Value.cbData = 1;
    ext.Value.pbData = &dummy;
    return match_dns_to_subject_alt_name(&ext, server_name);
}

int main(void)
{
    static const BYTE ipv6_loop[16] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
    static const BYTE ipv4_addr[4] = {1,2,3,4};

    /* Valid DNS & wildcard matches (Windows 11 24H2 verified) */
    HOST_CHECK(run_dns_san(L"*.example.com", L"www.example.com") == TRUE);
    HOST_CHECK(run_dns_san(L"*.example.com", L"WWW.EXAMPLE.COM") == TRUE);
    HOST_CHECK(run_dns_san(L"*.example.com", L".example.com") == TRUE);
    HOST_CHECK(run_dns_san(L"www*.example.com", L"www1.example.com") == TRUE);
    HOST_CHECK(run_dns_san(L"www*.example.com", L"www.example.com") == TRUE);
    HOST_CHECK(run_dns_san(L"www.example.com", L"www.example.com") == TRUE);

    /* Rejected wildcard cases (Windows 11 24H2 verified) */
    HOST_CHECK(run_dns_san(L"*.com", L"evil.com") == FALSE);
    HOST_CHECK(run_dns_san(L"*.", L"foo.") == FALSE);
    HOST_CHECK(run_dns_san(L"*", L"foo.bar") == FALSE);
    HOST_CHECK(run_dns_san(L"*.example.", L"a.example.") == FALSE);
    HOST_CHECK(run_dns_san(L"*.2.3.4", L"1.2.3.4") == FALSE);
    HOST_CHECK(run_dns_san(L"*www.example.com", L"awww.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"*.example.com", L"a.b.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"a.*.example.com", L"a.b.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"*.*.example.com", L"a.b.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"*.*.example.com", L"a.*.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"www*.example.com", L"ww.example.com") == FALSE);
    HOST_CHECK(run_dns_san(L"www.example.com", L"www.example.com.") == FALSE);
    HOST_CHECK(run_dns_san(L"www.example.com.", L"www.example.com") == FALSE);

    /* IPv4 & IPv6 iPAddress SANs including bracketed IPv6 literal */
    HOST_CHECK(run_ip_san(ipv4_addr, sizeof(ipv4_addr), L"1.2.3.4") == TRUE);
    HOST_CHECK(run_ip_san(ipv4_addr, sizeof(ipv4_addr), L"1.2.3.5") == FALSE);
    HOST_CHECK(run_ip_san(ipv6_loop, sizeof(ipv6_loop), L"::1") == TRUE);
    HOST_CHECK(run_ip_san(ipv6_loop, sizeof(ipv6_loop), L"[::1]") == TRUE);
    HOST_CHECK(run_ip_san(ipv6_loop, sizeof(ipv6_loop), L"[::2]") == FALSE);
    HOST_CHECK(run_ip_san(ipv6_loop, sizeof(ipv6_loop), L"[::1") == FALSE);
    HOST_CHECK(run_ip_san(ipv6_loop, sizeof(ipv6_loop), L"[]") == FALSE);

    /* Decode failure path returns FALSE cleanly */
    {
        CERT_EXTENSION ext;
        BYTE dummy = 0;
        memset(&ext, 0, sizeof(ext));
        ext.Value.cbData = 1;
        ext.Value.pbData = &dummy;
        g_decode_fail = 1;
        HOST_CHECK(match_dns_to_subject_alt_name(&ext, L"www.example.com") == FALSE);
    }

    return HOST_CHECK_DONE();
}
