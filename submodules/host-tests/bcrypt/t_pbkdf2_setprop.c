/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Parameter validation for BCryptDeriveKeyPBKDF2 and BCryptSetProperty
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdlib.h>
#include <string.h>

#define WIN32_NO_STATUS
#include <windef.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <winbase.h>
#include <winternl.h>
#include <bcrypt.h>

#define _NTSECAPI_H
#define _WINE_NTSECAPI_H
#define RtlGenRandom SystemFunction036
BOOLEAN WINAPI SystemFunction036(PVOID buf, ULONG len);

#ifndef BCRYPT_DESX_ALGORITHM
static const WCHAR BCRYPT_DESX_ALGORITHM[] = L"DESX";
#endif
#ifndef BCRYPT_3DES_112_ALGORITHM
static const WCHAR BCRYPT_3DES_112_ALGORITHM[] = L"3DES_112";
#endif

#define SYMCRYPT_IGNORE_PLATFORM

static void *test_aligned_alloc(size_t sz, size_t align)
{
    void *p = NULL;
    if (align < sizeof(void *)) align = sizeof(void *);
    if (posix_memalign(&p, align, sz ? sz : 1) != 0) return NULL;
    return p;
}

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

#define _aligned_malloc(s, a) test_aligned_alloc((s), (a))
#define _aligned_free(p) free(p)
#define wcsicmp host_wcsicmp
#define _wcsicmp host_wcsicmp

#include "dll/win32/bcrypt/bcrypt_main.c"

#undef _aligned_malloc
#undef _aligned_free
#undef wcsicmp
#undef _wcsicmp

#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

void WINAPI InitializeCriticalSection(CRITICAL_SECTION *cs) { memset(cs, 0, sizeof(*cs)); }
void WINAPI DeleteCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
void WINAPI EnterCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
void WINAPI LeaveCriticalSection(CRITICAL_SECTION *cs) { (void)cs; }
HANDLE WINAPI GetProcessHeap(void) { return (HANDLE)(ULONG_PTR)1; }
LPVOID WINAPI HeapAlloc(HANDLE h, DWORD flags, SIZE_T sz) { (void)h; return (flags & HEAP_ZERO_MEMORY) ? calloc(1, sz ? sz : 1) : malloc(sz ? sz : 1); }
BOOL WINAPI HeapFree(HANDLE h, DWORD flags, LPVOID p) { (void)h; (void)flags; free(p); return TRUE; }
BOOLEAN WINAPI SystemFunction036(PVOID buf, ULONG len) { memset(buf, 0x42, len); return TRUE; }
NTSTATUS WINAPI NtClose(HANDLE h) { (void)h; return STATUS_SUCCESS; }
INT WINAPI lstrlenW(LPCWSTR s) { INT n = 0; if (!s) return 0; while (s[n]) n++; return n; }

NTSTATUS RsaEncryptData(const RSA_REQUEST *r, ULONG *out) { (void)r;(void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaDecryptData(const RSA_REQUEST *r, ULONG *out) { (void)r;(void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaSignHashData(const RSA_REQUEST *r, ULONG *out) { (void)r;(void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaVerifyHashSignature(const RSA_REQUEST *r, const UCHAR *sig, ULONG sig_len) { (void)r;(void)sig;(void)sig_len; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaExportKeyBlob(BCRYPT_KEY_HANDLE h, const WCHAR *t, UCHAR *o, ULONG ol, ULONG *rl) { (void)h;(void)t;(void)o;(void)ol;(void)rl; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaImportKeyBlob(BCRYPT_KEY_HANDLE *h, ULONG *b, const WCHAR *t, const UCHAR *i, ULONG il) { (void)h;(void)b;(void)t;(void)i;(void)il; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaGenerateKeyPair(ULONG b, BCRYPT_KEY_HANDLE *h) { (void)b;(void)h; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaFinalizeKeyPair(BCRYPT_KEY_HANDLE h) { (void)h; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaDuplicateKey(BCRYPT_KEY_HANDLE s, BCRYPT_KEY_HANDLE *d) { (void)s;(void)d; return STATUS_NOT_IMPLEMENTED; }
VOID RsaDestroyKey(BCRYPT_KEY_HANDLE h) { (void)h; }

static int g_pbkdf2_calls = 0;
const SYMCRYPT_MAC *const SymCryptHmacSha1Algorithm = (const SYMCRYPT_MAC *)(ULONG_PTR)1;
const SYMCRYPT_MAC *const SymCryptHmacSha256Algorithm = (const SYMCRYPT_MAC *)(ULONG_PTR)2;
const SYMCRYPT_MAC *const SymCryptHmacSha384Algorithm = (const SYMCRYPT_MAC *)(ULONG_PTR)3;
const SYMCRYPT_MAC *const SymCryptHmacSha512Algorithm = (const SYMCRYPT_MAC *)(ULONG_PTR)4;
const SYMCRYPT_BLOCKCIPHER *const SymCryptAesBlockCipher = (const SYMCRYPT_BLOCKCIPHER *)(ULONG_PTR)1;
const SYMCRYPT_BLOCKCIPHER *const SymCryptDesBlockCipher = NULL;
const SYMCRYPT_BLOCKCIPHER *const SymCryptDesxBlockCipher = NULL;
const SYMCRYPT_BLOCKCIPHER *const SymCryptRc2BlockCipher = NULL;
const SYMCRYPT_BLOCKCIPHER *const SymCrypt3DesBlockCipher = NULL;
const SYMCRYPT_HASH *const SymCryptMd2Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptMd4Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptMd5Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptSha1Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptSha256Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptSha384Algorithm = NULL;
const SYMCRYPT_HASH *const SymCryptSha512Algorithm = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsCurve25519 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP256 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP384 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP521 = NULL;

SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptPbkdf2(
    PCSYMCRYPT_MAC pMacAlgorithm,
    PCBYTE pbPassword, SIZE_T cbPassword,
    PCBYTE pbSalt, SIZE_T cbSalt,
    UINT64 iterationCnt,
    PBYTE pbResult, SIZE_T cbResult)
{
    (void)pMacAlgorithm; (void)iterationCnt;
    g_pbkdf2_calls++;
    if ((!pbPassword && cbPassword) || (!pbSalt && cbSalt) || !pbResult || !cbResult)
        return SYMCRYPT_INVALID_ARGUMENT;
    memset(pbResult, 0x7E, cbResult);
    return SYMCRYPT_NO_ERROR;
}

VOID SYMCRYPT_CALL SymCryptWipe(PVOID p, SIZE_T n) { memset(p, 0, n); }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptAesExpandKey(PSYMCRYPT_AES_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmExpandKey(PSYMCRYPT_GCM_EXPANDED_KEY k, PCSYMCRYPT_BLOCKCIPHER c, PCBYTE b, SIZE_T n) { (void)k;(void)c;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
VOID SYMCRYPT_CALL SymCryptGcmInit(PSYMCRYPT_GCM_STATE s, PCSYMCRYPT_GCM_EXPANDED_KEY k, PCBYTE n, SIZE_T cn) { (void)s;(void)k;(void)n;(void)cn; }
VOID SYMCRYPT_CALL SymCryptGcmAuthPart(PSYMCRYPT_GCM_STATE s, PCBYTE a, SIZE_T ca) { (void)s;(void)a;(void)ca; }
VOID SYMCRYPT_CALL SymCryptGcmEncryptPart(PSYMCRYPT_GCM_STATE s, PCBYTE src, PBYTE dst, SIZE_T cb) { (void)s;(void)src;(void)dst;(void)cb; }
VOID SYMCRYPT_CALL SymCryptGcmDecryptPart(PSYMCRYPT_GCM_STATE s, PCBYTE src, PBYTE dst, SIZE_T cb) { (void)s;(void)src;(void)dst;(void)cb; }
VOID SYMCRYPT_CALL SymCryptGcmEncryptFinal(PSYMCRYPT_GCM_STATE s, PBYTE t, SIZE_T ct) { (void)s;(void)t;(void)ct; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmDecryptFinal(PSYMCRYPT_GCM_STATE s, PCBYTE t, SIZE_T ct) { (void)s;(void)t;(void)ct; return SYMCRYPT_NO_ERROR; }
VOID SYMCRYPT_CALL SymCryptEcbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptEcbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCbcEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCbcDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCfbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCfbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv;(void)s;(void)d;(void)n; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptDesExpandKey(PSYMCRYPT_DES_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptDesxExpandKey(PSYMCRYPT_DESX_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptRc2ExpandKey(PSYMCRYPT_RC2_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCrypt3DesExpandKey(PSYMCRYPT_3DES_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
PSYMCRYPT_DLGROUP SYMCRYPT_CALL SymCryptDlgroupAllocate(UINT32 p, UINT32 q) { (void)p;(void)q; return NULL; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptDlgroupSetValue(PCBYTE p, SIZE_T cp, PCBYTE q, SIZE_T cq, PCBYTE g, SIZE_T cg, SYMCRYPT_NUMBER_FORMAT f, PCSYMCRYPT_HASH h, PCBYTE s, SIZE_T cs, UINT32 c, SYMCRYPT_DLGROUP_FIPS fi, PSYMCRYPT_DLGROUP d) { (void)p;(void)cp;(void)q;(void)cq;(void)g;(void)cg;(void)f;(void)h;(void)s;(void)cs;(void)c;(void)fi;(void)d; return SYMCRYPT_INVALID_ARGUMENT; }
VOID SYMCRYPT_CALL SymCryptEckeyFree(PSYMCRYPT_ECKEY k) { (void)k; }
VOID SYMCRYPT_CALL SymCryptEcurveFree(PSYMCRYPT_ECURVE c) { (void)c; }
VOID SYMCRYPT_CALL SymCryptDlkeyFree(PSYMCRYPT_DLKEY k) { (void)k; }
VOID SYMCRYPT_CALL SymCryptDlgroupFree(PSYMCRYPT_DLGROUP g) { (void)g; }
VOID SYMCRYPT_CALL SymCryptRsakeyFree(PSYMCRYPT_RSAKEY k) { (void)k; }

static void test_pbkdf2(void)
{
    BCRYPT_ALG_HANDLE hHmac = NULL, hPlain = NULL;
    UCHAR pw[4] = {'p','a','s','s'};
    UCHAR salt[4] = {'s','a','l','t'};
    UCHAR out[32];

    HOST_CHECK(BCryptOpenAlgorithmProvider(&hHmac, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG) == STATUS_SUCCESS);
    HOST_CHECK(BCryptOpenAlgorithmProvider(&hPlain, BCRYPT_SHA256_ALGORITHM, NULL, 0) == STATUS_SUCCESS);
    if (!hHmac || !hPlain) goto cleanup;

    /* Invalid handles */
    HOST_CHECK(BCryptDeriveKeyPBKDF2(NULL, pw, 4, salt, 4, 1, out, 32, 0) == STATUS_INVALID_HANDLE);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hPlain, pw, 4, salt, 4, 1, out, 32, 0) == STATUS_INVALID_HANDLE);

    /* Invalid parameters: flags, iterations, key, key_len, null+nonzero pwd/salt */
    g_pbkdf2_calls = 0;
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, salt, 4, 1, out, 32, 1) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, salt, 4, 0, out, 32, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, salt, 4, 1, NULL, 32, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, salt, 4, 1, out, 0, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, NULL, 4, salt, 4, 1, out, 32, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, NULL, 4, 1, out, 32, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(g_pbkdf2_calls == 0);

    /* Valid calls including NULL+0 pwd and NULL+0 salt */
    memset(out, 0, sizeof(out));
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, salt, 4, 1, out, 32, 0) == STATUS_SUCCESS);
    HOST_CHECK(out[0] == 0x7E && out[31] == 0x7E);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, NULL, 0, salt, 4, 1, out, 32, 0) == STATUS_SUCCESS);
    HOST_CHECK(BCryptDeriveKeyPBKDF2(hHmac, pw, 4, NULL, 0, 1, out, 32, 0) == STATUS_SUCCESS);
    HOST_CHECK(g_pbkdf2_calls == 3);

cleanup:
    if (hPlain) BCryptCloseAlgorithmProvider(hPlain, 0);
    if (hHmac) BCryptCloseAlgorithmProvider(hHmac, 0);
}

static void test_setprop(void)
{
    BCRYPT_ALG_HANDLE hAes = NULL;
    DWORD bogus[8];

    memset(bogus, 0, sizeof(bogus));
    HOST_CHECK(BCryptOpenAlgorithmProvider(&hAes, BCRYPT_AES_ALGORITHM, NULL, 0) == STATUS_SUCCESS);
    if (!hAes) return;

    /* Invalid handles (NULL and bogus magic object) */
    HOST_CHECK(BCryptSetProperty(NULL, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == STATUS_INVALID_HANDLE);
    HOST_CHECK(BCryptSetProperty((BCRYPT_HANDLE)bogus, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == STATUS_INVALID_HANDLE);
    HOST_CHECK(BCryptSetProperty((BCRYPT_ALG_HANDLE)0x00000111, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == STATUS_ACCESS_DENIED);

    /* NULL prop, NULL value, non-zero flags */
    HOST_CHECK(BCryptSetProperty(hAes, NULL, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, NULL, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, NULL, 0, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 1) == STATUS_INVALID_PARAMETER);

    /* Valid property set succeeds */
    HOST_CHECK(BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) == STATUS_SUCCESS);

    BCryptCloseAlgorithmProvider(hAes, 0);
}

int main(void)
{
    test_pbkdf2();
    test_setprop();
    return HOST_CHECK_DONE();
}
