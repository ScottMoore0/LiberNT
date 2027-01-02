/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     PKCS#7 block padding validation for AES CBC/ECB/CFB and legacy ciphers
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

static void *test_alloc(size_t sz, int zero)
{
    if (g_fail_alloc_after == 0) return NULL;
    if (g_fail_alloc_after > 0) g_fail_alloc_after--;
    return zero ? calloc(1, sz ? sz : 1) : malloc(sz ? sz : 1);
}

static void *test_aligned_alloc(size_t sz, size_t align)
{
    void *p = NULL;
    if (g_fail_alloc_after == 0) return NULL;
    if (g_fail_alloc_after > 0) g_fail_alloc_after--;
    if (align < sizeof(void *)) align = sizeof(void *);
    if (posix_memalign(&p, align, sz ? sz : 1) != 0) return NULL;
    return p;
}

static void test_free(void *p) { free(p); }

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

/* Invertible XOR-0x5A block cipher mock so encrypt/decrypt roundtrips faithfully */
const SYMCRYPT_BLOCKCIPHER *const SymCryptAesBlockCipher = (const SYMCRYPT_BLOCKCIPHER *)(ULONG_PTR)1;
const SYMCRYPT_BLOCKCIPHER *const SymCryptDesBlockCipher = (const SYMCRYPT_BLOCKCIPHER *)(ULONG_PTR)2;
const SYMCRYPT_BLOCKCIPHER *const SymCryptDesxBlockCipher = NULL;
const SYMCRYPT_BLOCKCIPHER *const SymCryptRc2BlockCipher = NULL;
const SYMCRYPT_BLOCKCIPHER *const SymCrypt3DesBlockCipher = (const SYMCRYPT_BLOCKCIPHER *)(ULONG_PTR)3;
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

VOID SYMCRYPT_CALL SymCryptWipe(PVOID p, SIZE_T n) { memset(p, 0, n); }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptAesExpandKey(PSYMCRYPT_AES_EXPANDED_KEY k, PCBYTE b, SIZE_T n) { (void)k;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmExpandKey(PSYMCRYPT_GCM_EXPANDED_KEY k, PCSYMCRYPT_BLOCKCIPHER c, PCBYTE b, SIZE_T n) { (void)k;(void)c;(void)b;(void)n; return SYMCRYPT_NO_ERROR; }
VOID SYMCRYPT_CALL SymCryptGcmInit(PSYMCRYPT_GCM_STATE s, PCSYMCRYPT_GCM_EXPANDED_KEY k, PCBYTE n, SIZE_T cn) { (void)s;(void)k;(void)n;(void)cn; }
VOID SYMCRYPT_CALL SymCryptGcmAuthPart(PSYMCRYPT_GCM_STATE s, PCBYTE a, SIZE_T ca) { (void)s;(void)a;(void)ca; }
VOID SYMCRYPT_CALL SymCryptGcmEncryptPart(PSYMCRYPT_GCM_STATE s, PCBYTE src, PBYTE dst, SIZE_T cb) { (void)s;(void)src;(void)dst;(void)cb; }
VOID SYMCRYPT_CALL SymCryptGcmDecryptPart(PSYMCRYPT_GCM_STATE s, PCBYTE src, PBYTE dst, SIZE_T cb) { (void)s;(void)src;(void)dst;(void)cb; }
VOID SYMCRYPT_CALL SymCryptGcmEncryptFinal(PSYMCRYPT_GCM_STATE s, PBYTE t, SIZE_T ct) { (void)s;(void)t;(void)ct; }
SYMCRYPT_ERROR SYMCRYPT_CALL SymCryptGcmDecryptFinal(PSYMCRYPT_GCM_STATE s, PCBYTE t, SIZE_T ct) { (void)s;(void)t;(void)ct; return SYMCRYPT_NO_ERROR; }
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

static void xor_bytes(PCBYTE src, PBYTE dst, SIZE_T n)
{
    SIZE_T i;
    for (i = 0; i < n; i++) dst[i] = src[i] ^ 0x5A;
}

VOID SYMCRYPT_CALL SymCryptEcbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k; xor_bytes(s, d, n); }
VOID SYMCRYPT_CALL SymCryptEcbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k; xor_bytes(s, d, n); }
VOID SYMCRYPT_CALL SymCryptCbcEncrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv; xor_bytes(s, d, n); }
VOID SYMCRYPT_CALL SymCryptCbcDecrypt(PCSYMCRYPT_BLOCKCIPHER c, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)k;(void)iv; xor_bytes(s, d, n); }
VOID SYMCRYPT_CALL SymCryptCfbEncrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv; xor_bytes(s, d, n); }
VOID SYMCRYPT_CALL SymCryptCfbDecrypt(PCSYMCRYPT_BLOCKCIPHER c, SIZE_T bs, PCVOID k, PBYTE iv, PCBYTE s, PBYTE d, SIZE_T n) { (void)c;(void)bs;(void)k;(void)iv; xor_bytes(s, d, n); }

static void test_cipher_padding(const WCHAR *alg_name, const WCHAR *mode, ULONG key_len, ULONG block_size)
{
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_KEY_HANDLE hKey = NULL;
    UCHAR keyBytes[24];
    UCHAR iv[16], plain[16], cipher[16], out[32];
    ULONG ret_len = 0;
    NTSTATUS st;
    int use_iv = (wcscmp(mode, BCRYPT_CHAIN_MODE_ECB) != 0);

    memset(keyBytes, 0x22, sizeof(keyBytes));
    st = BCryptOpenAlgorithmProvider(&hAlg, alg_name, NULL, 0);
    HOST_CHECK(st == STATUS_SUCCESS && hAlg != NULL);
    if (!hAlg) return;

    st = BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE, (UCHAR *)mode, (ULONG)((wcslen(mode) + 1) * sizeof(WCHAR)), 0);
    HOST_CHECK(st == STATUS_SUCCESS);

    st = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, keyBytes, key_len, 0);
    HOST_CHECK(st == STATUS_SUCCESS && hKey != NULL);
    if (!hKey) goto cleanup;

    /* 1. pad == 0 must be rejected with STATUS_DATA_ERROR */
    memset(plain, 0x41, block_size);
    plain[block_size - 1] = 0x00;
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, sizeof(out), &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_DATA_ERROR);

    /* 2. pad > block_size (block_size + 1) must be rejected with STATUS_DATA_ERROR */
    memset(plain, 0x41, block_size);
    plain[block_size - 1] = (UCHAR)(block_size + 1);
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, sizeof(out), &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_DATA_ERROR);

    /* 3. Mismatched padding byte (e.g., [..., 0x99, 0x04, 0x04, 0x04]) must be rejected with STATUS_DATA_ERROR */
    memset(plain, 0x41, block_size);
    plain[block_size - 4] = 0x99;
    plain[block_size - 3] = 0x04;
    plain[block_size - 2] = 0x04;
    plain[block_size - 1] = 0x04;
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, sizeof(out), &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_DATA_ERROR);

    /* 4. Valid pad == 1 boundary succeeds */
    memset(plain, 0x41, block_size);
    plain[block_size - 1] = 0x01;
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, sizeof(out), &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == block_size - 1);

    /* 5. Valid full-block pad == block_size succeeds with ret_len == 0 */
    memset(plain, (int)block_size, block_size);
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, sizeof(out), &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == 0);

    /* 6. Valid multi-byte pad == 4 with exact output buffer succeeds, output_len = block_size - 5 fails BUFFER_TOO_SMALL */
    memset(plain, 0x41, block_size);
    memset(plain + block_size - 4, 0x04, 4);
    memset(iv, 0, sizeof(iv));
    HOST_CHECK(BCryptEncrypt(hKey, plain, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, cipher, block_size, &ret_len, 0) == STATUS_SUCCESS);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, block_size - 4, &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_SUCCESS && ret_len == block_size - 4);
    memset(iv, 0, sizeof(iv));
    st = BCryptDecrypt(hKey, cipher, block_size, NULL, use_iv ? iv : NULL, use_iv ? block_size : 0, out, block_size - 5, &ret_len, BCRYPT_BLOCK_PADDING);
    HOST_CHECK(st == STATUS_BUFFER_TOO_SMALL && ret_len == block_size - 4);

cleanup:
    if (hKey) BCryptDestroyKey(hKey);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
}

int main(void)
{
    test_cipher_padding(BCRYPT_AES_ALGORITHM, BCRYPT_CHAIN_MODE_CBC, 16, 16);
    test_cipher_padding(BCRYPT_AES_ALGORITHM, BCRYPT_CHAIN_MODE_ECB, 16, 16);
    test_cipher_padding(BCRYPT_AES_ALGORITHM, BCRYPT_CHAIN_MODE_CFB, 16, 16);
    test_cipher_padding(BCRYPT_3DES_ALGORITHM, BCRYPT_CHAIN_MODE_CBC, 24, 8);
    return HOST_CHECK_DONE();
}
