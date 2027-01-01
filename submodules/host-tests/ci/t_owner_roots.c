/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify owner-configured X.509 trust roots and SHA-256 allowlist in Code Integrity
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libernt/ci.h>
#include "sdk/lib/ci/authenticode.c"

void *CiAllocate(size_t Count, size_t Size)
{
    return calloc(Count, Size);
}

void CiFree(void *Allocation)
{
    free(Allocation);
}

static int Failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); ++Failures; } \
} while (0)

typedef struct _MEM_FILE
{
    const unsigned char *Data;
    size_t Size;
} MEM_FILE;

static int MemRead(void *Context, uint64_t Offset, void *Buffer, size_t Length)
{
    MEM_FILE *Mem = Context;
    if (Offset > Mem->Size || Length > Mem->Size - Offset)
        return 0;
    memcpy(Buffer, Mem->Data + Offset, Length);
    return 1;
}

int main(void)
{
    unsigned char DigestA[32], DigestB[32];
    unsigned char Allowlist[2][32];
    unsigned char Junk[64] = { 0x30, 0x03, 0x02, 0x01, 0x00 };
    CI_TRUST_ROOT BadRoot = { Junk, sizeof(Junk) };
    CI_TRUST_ROOT MsRoot = { CiMicrosoftRoot2010, sizeof(CiMicrosoftRoot2010) };
    MEM_FILE Mem = { Junk, sizeof(Junk) };

    /* 1. SHA-256 allowlist matching */
    CHECK(CiSha256((const unsigned char *)"LiberNT-owner-driver", 20, DigestA) == 1, "CiSha256 A");
    CHECK(CiSha256((const unsigned char *)"LiberNT-untrusted", 17, DigestB) == 1, "CiSha256 B");
    memset(Allowlist[0], 0x5A, 32);
    memcpy(Allowlist[1], DigestA, 32);

    CHECK(CiDigestInAllowlist(DigestA, Allowlist, 2) == 1, "allowlist finds DigestA");
    CHECK(CiDigestInAllowlist(DigestB, Allowlist, 2) == 0, "allowlist rejects DigestB");
    CHECK(CiDigestInAllowlist(DigestA, Allowlist, 0) == 0, "empty allowlist fails closed");
    CHECK(CiDigestInAllowlist(NULL, Allowlist, 2) == 0, "NULL digest fails closed");

    /* 2. Custom roots fail closed on empty/malformed roots and non-PE inputs */
    CHECK(CiVerifyImageWithRoots(MemRead, &Mem, Mem.Size, 1750000000ULL, &BadRoot, 0) == 0,
          "zero root count fails closed");
    CHECK(CiVerifyImageWithRoots(MemRead, &Mem, Mem.Size, 1750000000ULL, &BadRoot, 1) == 0,
          "malformed root + non-PE fails closed");
    CHECK(CiCatalogListsImageWithRoots(Junk, sizeof(Junk), DigestA, DigestA, 1750000000ULL, &MsRoot, 0) == 0,
          "catalog with zero root count fails closed");
    CHECK(CiCatalogListsImageWithRoots(Junk, sizeof(Junk), DigestA, DigestA, 1750000000ULL, &BadRoot, 1) == 0,
          "malformed catalog with malformed root fails closed");

    /* 3. Valid DER root parses cleanly under mbedtls */
    {
        mbedtls_x509_crt RootCrt;
        mbedtls_x509_crt_init(&RootCrt);
        CHECK(mbedtls_x509_crt_parse_der(&RootCrt, MsRoot.Der, MsRoot.Size) == 0, "valid DER root parses");
        mbedtls_x509_crt_free(&RootCrt);
    }

    printf("ci.owner_roots: %d failures\n", Failures);
    return Failures ? 1 : 0;
}
