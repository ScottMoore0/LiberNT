/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     AES-GCM zero-length tag generation, size query, and parameter validation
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

static int g_fail_alloc_after = -1;
static int g_alloc_count = 0;

static void *test_alloc(size_t sz, int zero)
{
    if (g_fail_alloc_after == 0)
        return NULL;
    if (g_fail_alloc_after > 0)
        g_fail_alloc_after--;
    g_alloc_count++;
    return zero ? calloc(1, sz ? sz : 1) : malloc(sz ? sz : 1);
}

static void *test_aligned_alloc(size_t sz, size_t align)
{
    void *p = NULL;
    if (g_fail_alloc_after == 0)
        return NULL;
    if (g_fail_alloc_after > 0)
        g_fail_alloc_after--;
    if (align < sizeof(void *))
        align = sizeof(void *);
    if (posix_memalign(&p, align, sz ? sz : 1) != 0)
        return NULL;
    g_alloc_count++;
    return p;
}

static void test_free(void *p)
{
    if (p)
    {
        g_alloc_count--;
        free(p);
    }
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
#define _aligned_free(p) test_free(p)
#define wcsicmp host_wcsicmp
#define _wcsicmp host_wcsicmp
#define malloc(s) test_alloc((s), 0)
#define calloc(n, s) test_alloc((n) * (s), 1)
#define free(p) test_free(p)

#include "dll/win32/bcrypt/bcrypt_main.c"

#undef malloc
#undef calloc
#undef free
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
LPVOID WINAPI HeapAlloc(HANDLE h, DWORD flags, SIZE_T sz) { (void)h; return test_alloc(sz, (flags & HEAP_ZERO_MEMORY) != 0); }
BOOL WINAPI HeapFree(HANDLE h, DWORD flags, LPVOID p) { (void)h; (void)flags; test_free(p); return TRUE; }
BOOLEAN WINAPI SystemFunction036(PVOID buf, ULONG len) { memset(buf, 0x42, len); return TRUE; }
NTSTATUS WINAPI NtClose(HANDLE h) { (void)h; return STATUS_SUCCESS; }

/* RSA helpers referenced by bcrypt_main.c (unused in GCM path) */
NTSTATUS RsaEncryptData(const RSA_REQUEST *r, ULONG *out) { (void)r; (void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaDecryptData(const RSA_REQUEST *r, ULONG *out) { (void)r; (void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaSignHashData(const RSA_REQUEST *r, ULONG *out) { (void)r; (void)out; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaVerifyHashSignature(const RSA_REQUEST *r, const UCHAR *sig, ULONG sig_len) { (void)r; (void)sig; (void)sig_len; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaExportKeyBlob(BCRYPT_KEY_HANDLE h, const WCHAR *t, UCHAR *o, ULONG ol, ULONG *rl) { (void)h; (void)t; (void)o; (void)ol; (void)rl; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaImportKeyBlob(BCRYPT_KEY_HANDLE *h, ULONG *b, const WCHAR *t, const UCHAR *i, ULONG il) { (void)h; (void)b; (void)t; (void)i; (void)il; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaGenerateKeyPair(ULONG b, BCRYPT_KEY_HANDLE *h) { (void)b; (void)h; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaFinalizeKeyPair(BCRYPT_KEY_HANDLE h) { (void)h; return STATUS_NOT_IMPLEMENTED; }
NTSTATUS RsaDuplicateKey(BCRYPT_KEY_HANDLE s, BCRYPT_KEY_HANDLE *d) { (void)s; (void)d; return STATUS_NOT_IMPLEMENTED; }
VOID RsaDestroyKey(BCRYPT_KEY_HANDLE h) { (void)h; }

/* SymCrypt GCM spy implementation to observe exact invocations and tags */
static int g_gcm_init_calls = 0;
static int g_gcm_auth_calls = 0;
static int g_gcm_enc_part_calls = 0;
static int g_gcm_dec_part_calls = 0;
static int g_gcm_enc_final_calls = 0;
static int g_gcm_dec_final_calls = 0;
static int g_gcm_null_aad_seen = 0;
static SIZE_T g_last_nonce_len = 0;
static SIZE_T g_last_aad_len = 0;
static BYTE g_expected_tag[16];

static void reset_spy(void)
{
    g_gcm_init_calls = 0;
    g_gcm_auth_calls = 0;
    g_gcm_enc_part_calls = 0;
    g_gcm_dec_part_calls = 0;
    g_gcm_enc_final_calls = 0;
    g_gcm_dec_final_calls = 0;
    g_gcm_null_aad_seen = 0;
    g_last_nonce_len = 0;
    g_last_aad_len = 0;
}

const SYMCRYPT_BLOCKCIPHER *const SymCryptAesBlockCipher = (const SYMCRYPT_BLOCKCIPHER *)(ULONG_PTR)1;

SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmExpandKey(
    PSYMCRYPT_GCM_EXPANDED_KEY pExpandedKey,
    PCSYMCRYPT_BLOCKCIPHER pBlockCipher,
    PCBYTE pbKey, SIZE_T cbKey)
{
    (void)pBlockCipher;
    if (!pbKey || (cbKey != 16 && cbKey != 24 && cbKey != 32))
        return SYMCRYPT_WRONG_KEY_SIZE;
    memset(pExpandedKey, 0x11, sizeof(*pExpandedKey));
    return SYMCRYPT_NO_ERROR;
}

VOID SYMCRYPT_CALL SymCryptGcmInit(
    PSYMCRYPT_GCM_STATE pState,
    PCSYMCRYPT_GCM_EXPANDED_KEY pExpandedKey,
    PCBYTE pbNonce, SIZE_T cbNonce)
{
    (void)pExpandedKey;
    memset(pState, 0, sizeof(*pState));
    g_gcm_init_calls++;
    g_last_nonce_len = cbNonce;
    memset(g_expected_tag, 0x5A, sizeof(g_expected_tag));
    if (pbNonce && cbNonce)
        g_expected_tag[0] ^= pbNonce[0];
}

VOID SYMCRYPT_CALL SymCryptGcmAuthPart(
    PSYMCRYPT_GCM_STATE pState,
    PCBYTE pbAuthData, SIZE_T cbAuthData)
{
    (void)pState;
    g_gcm_auth_calls++;
    g_last_aad_len = cbAuthData;
    if (!pbAuthData && cbAuthData)
        g_gcm_null_aad_seen = 1;
    if (pbAuthData && cbAuthData)
        g_expected_tag[1] ^= pbAuthData[0];
}

VOID SYMCRYPT_CALL SymCryptGcmEncryptPart(
    PSYMCRYPT_GCM_STATE pState,
    PCBYTE pbSrc, PBYTE pbDst, SIZE_T cbData)
{
    SIZE_T i;
    (void)pState;
    g_gcm_enc_part_calls++;
    for (i = 0; i < cbData; i++)
    {
        pbDst[i] = pbSrc[i] ^ 0xA5;
        g_expected_tag[2] ^= pbDst[i];
    }
}

VOID SYMCRYPT_CALL SymCryptGcmDecryptPart(
    PSYMCRYPT_GCM_STATE pState,
    PCBYTE pbSrc, PBYTE pbDst, SIZE_T cbData)
{
    SIZE_T i;
    (void)pState;
    g_gcm_dec_part_calls++;
    for (i = 0; i < cbData; i++)
    {
        g_expected_tag[2] ^= pbSrc[i];
        pbDst[i] = pbSrc[i] ^ 0xA5;
    }
}

VOID SYMCRYPT_CALL SymCryptGcmEncryptFinal(
    PSYMCRYPT_GCM_STATE pState,
    PBYTE pbTag, SIZE_T cbTag)
{
    (void)pState;
    g_gcm_enc_final_calls++;
    memcpy(pbTag, g_expected_tag, cbTag);
}

SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmDecryptFinal(
    PSYMCRYPT_GCM_STATE pState,
    PCBYTE pbTag, SIZE_T cbTag)
{
    (void)pState;
    g_gcm_dec_final_calls++;
    if (memcmp(pbTag, g_expected_tag, cbTag) != 0)
        return SYMCRYPT_AUTHENTICATION_FAILURE;
    return SYMCRYPT_NO_ERROR;
}

VOID SYMCRYPT_CALL SymCryptWipe(PVOID p, SIZE_T n) { memset(p, 0, n); }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptAesExpandKey(PSYMCRYPT_AES_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
VOID SYMCRYPT_CALL SymCryptEcbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptEcbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCbcEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCbcDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCfbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv;(void)s;(void)d;(void)n; }
VOID SYMCRYPT_CALL SymCryptCfbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv;(void)s;(void)d;(void)n; }
INT WINAPI lstrlenW(LPCWSTR s) { INT n = 0; if (!s) return 0; while (s[n]) n++; return n; }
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
const SYMCRYPT_MAC *const SymCryptHmacSha1Algorithm = NULL;
const SYMCRYPT_MAC *const SymCryptHmacSha256Algorithm = NULL;
const SYMCRYPT_MAC *const SymCryptHmacSha384Algorithm = NULL;
const SYMCRYPT_MAC *const SymCryptHmacSha512Algorithm = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsCurve25519 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP256 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP384 = NULL;
PCSYMCRYPT_ECURVE_PARAMS const SymCryptEcurveParamsNistP521 = NULL;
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

static void test_aes_gcm(void)
{
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_KEY_HANDLE hKey = NULL;
    UCHAR keyBytes[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    UCHAR nonce[12] = {0x11,2,3,4,5,6,7,8,9,10,11,12};
    UCHAR aad[4] = {'t','e','s','t'};
    UCHAR tag[16], pt[16], ct[16], dec[16];
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    ULONG ret_len = 0;
    NTSTATUS st;

    st = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, NULL, 0);
    HOST_CHECK(st == STATUS_SUCCESS && hAlg != NULL);
    if (!hAlg) return;

    st = BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
    HOST_CHECK(st == STATUS_SUCCESS);

    /* Allocation failure path must return STATUS_NO_MEMORY cleanly */
    g_fail_alloc_after = 0;
    st = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, keyBytes, sizeof(keyBytes), 0);
    g_fail_alloc_after = -1;
    HOST_CHECK(st == STATUS_NO_MEMORY && hKey == NULL);

    st = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, keyBytes, sizeof(keyBytes), 0);
    HOST_CHECK(st == STATUS_SUCCESS && hKey != NULL);
    if (!hKey) goto cleanup;

    /* 1. Zero-length plaintext with non-NULL input & output MUST compute GCM tag */
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce; info.cbNonce = sizeof(nonce);
    info.pbAuthData = aad; info.cbAuthData = sizeof(aad);
    info.pbTag = tag; info.cbTag = sizeof(tag);
    memset(tag, 0xCC, sizeof(tag));
    ret_len = 999;
    reset_spy();
    st = BCryptEncrypt(hKey, pt, 0, &info, NULL, 0, ct, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS);
    HOST_CHECK(ret_len == 0);
    HOST_CHECK(g_gcm_init_calls == 1);
    HOST_CHECK(g_gcm_auth_calls == 1);
    HOST_CHECK(g_gcm_enc_part_calls == 0);
    HOST_CHECK(g_gcm_enc_final_calls == 1);
    HOST_CHECK(memcmp(tag, g_expected_tag, 16) == 0);

    /* 2. Zero-length plaintext with NULL input & NULL output (GMAC pattern) MUST compute tag */
    memset(tag, 0xCC, sizeof(tag));
    ret_len = 999;
    reset_spy();
    st = BCryptEncrypt(hKey, NULL, 0, &info, NULL, 0, NULL, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS);
    HOST_CHECK(ret_len == 0);
    HOST_CHECK(g_gcm_init_calls == 1);
    HOST_CHECK(g_gcm_enc_final_calls == 1);
    HOST_CHECK(memcmp(tag, g_expected_tag, 16) == 0);

    /* 3. Zero-length decrypt with valid output checks tag (accepts good, rejects tampered) */
    reset_spy();
    st = BCryptDecrypt(hKey, ct, 0, &info, NULL, 0, dec, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == 0 && g_gcm_dec_final_calls == 1 && g_gcm_dec_part_calls == 0);

    tag[0] ^= 0xFF;
    reset_spy();
    st = BCryptDecrypt(hKey, ct, 0, &info, NULL, 0, dec, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_AUTH_TAG_MISMATCH && g_gcm_dec_final_calls == 1);
    tag[0] ^= 0xFF;

    /* 4. Size query (output == NULL, input_len == 16) succeeds even with NULL info */
    ret_len = 0;
    reset_spy();
    st = BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, NULL, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == 16 && g_gcm_init_calls == 0);

    ret_len = 0;
    reset_spy();
    st = BCryptEncrypt(hKey, pt, 16, NULL, NULL, 0, NULL, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == 16 && g_gcm_init_calls == 0);

    ret_len = 0;
    reset_spy();
    st = BCryptDecrypt(hKey, ct, 16, NULL, NULL, 0, NULL, 0, &ret_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == 16 && g_gcm_init_calls == 0);

    /* 5. NULL ret_len returns STATUS_INVALID_PARAMETER on both encrypt and decrypt */
    st = BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, NULL, 0);
    HOST_CHECK(st == STATUS_INVALID_PARAMETER);
    st = BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, NULL, 0);
    HOST_CHECK(st == STATUS_INVALID_PARAMETER);

    /* 6. Parameter validation on info: NULL, cbSize, dwInfoVersion, pbNonce, cbNonce, pbTag, cbTag */
    st = BCryptEncrypt(hKey, pt, 16, NULL, NULL, 0, ct, 16, &ret_len, 0);
    HOST_CHECK(st == STATUS_INVALID_PARAMETER);
    st = BCryptDecrypt(hKey, ct, 16, NULL, NULL, 0, dec, 16, &ret_len, 0);
    HOST_CHECK(st == STATUS_INVALID_PARAMETER);

    info.cbSize = 4;
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    info.cbSize = sizeof(info);

    info.dwInfoVersion = 2;
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    info.dwInfoVersion = BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO_VERSION;

    info.cbNonce = 0;
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    info.cbNonce = sizeof(nonce);

    info.cbTag = 11;
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);

    info.cbTag = 17;
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_INVALID_PARAMETER);

    /* 7. Valid tag length boundaries 12..16 + roundtrip */
    memset(pt, 0x33, sizeof(pt));
    for (ULONG tl = 12; tl <= 16; tl++)
    {
        info.cbTag = tl;
        HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_SUCCESS);
        HOST_CHECK(ret_len == 16);
        HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 16, &ret_len, 0) == STATUS_SUCCESS);
        HOST_CHECK(ret_len == 16 && memcmp(dec, pt, 16) == 0);
    }

    /* 8. NULL pbAuthData with non-zero cbAuthData must not call SymCryptGcmAuthPart(NULL, 4) */
    info.cbTag = 16;
    info.pbAuthData = NULL;
    info.cbAuthData = 4;
    reset_spy();
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 16, &ret_len, 0) == STATUS_SUCCESS);
    HOST_CHECK(g_gcm_auth_calls == 0 && g_gcm_null_aad_seen == 0);

    /* 9. Short output buffer returns STATUS_BUFFER_TOO_SMALL */
    HOST_CHECK(BCryptEncrypt(hKey, pt, 16, &info, NULL, 0, ct, 8, &ret_len, 0) == STATUS_BUFFER_TOO_SMALL);
    HOST_CHECK(BCryptDecrypt(hKey, ct, 16, &info, NULL, 0, dec, 8, &ret_len, 0) == STATUS_BUFFER_TOO_SMALL);

cleanup:
    if (hKey) BCryptDestroyKey(hKey);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
}

int main(void)
{
    test_aes_gcm();
    return HOST_CHECK_DONE();
}
