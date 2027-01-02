/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify owner-controlled UEFI Secure Boot PK/KEK/db/dbx/MOK and tampered-PE rejection
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libernt/ci.h>
#include "sdk/lib/ci/authenticode.c"
#include "sdk/lib/ci/secureboot.c"
#include "ci_owner_fixtures.h"

void *CiAllocate(size_t Count, size_t Size)
{
    return calloc(Count, Size);
}

void CiFree(void *Allocation)
{
    free(Allocation);
}

static int Failures = 0;
static int Checks = 0;

#define CHECK(cond, msg) do { \
    ++Checks; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); ++Failures; } \
} while (0)

typedef struct _MEM_FILE
{
    const unsigned char *Data;
    size_t Size;
} MEM_FILE;

static int MemRead(void *Context, uint64_t Offset, void *Buffer, size_t Length)
{
    MEM_FILE *Mem = (MEM_FILE *)Context;
    if (Offset > Mem->Size || Length > Mem->Size - Offset)
        return 0;
    memcpy(Buffer, Mem->Data + Offset, Length);
    return 1;
}

static void PutLe16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void PutLe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

/* Construct a minimal well-formed PE32+ EFI image (bootmgfw.efi fixture) */
static size_t BuildMinimalPe64(uint8_t *Buf, size_t Cap)
{
    const uint32_t PeOff = 0x80U;
    const uint32_t OptSize = 0xF0U;
    const uint32_t SecOff = PeOff + 24U + OptSize;
    const uint32_t RawOff = 0x200U;
    const uint32_t RawSize = 0x200U;

    if (Cap < RawOff + RawSize)
        return 0;

    memset(Buf, 0, RawOff + RawSize);
    Buf[0] = 'M';
    Buf[1] = 'Z';
    PutLe32(Buf + 0x3C, PeOff);

    /* PE\0\0 + COFF header */
    Buf[PeOff + 0] = 'P';
    Buf[PeOff + 1] = 'E';
    PutLe16(Buf + PeOff + 4, 0x8664U); /* AMD64 */
    PutLe16(Buf + PeOff + 6, 1U);      /* NumberOfSections = 1 */
    PutLe16(Buf + PeOff + 20, (uint16_t)OptSize);
    PutLe16(Buf + PeOff + 22, 0x0022U);

    /* Optional header PE32+ */
    PutLe16(Buf + PeOff + 24, 0x020BU); /* PE32+ magic */
    PutLe32(Buf + PeOff + 24 + 60, RawOff); /* SizeOfHeaders */
    PutLe32(Buf + PeOff + 24 + 108, 16U);   /* NumberOfRvaAndSizes */

    /* Section header: .text */
    memcpy(Buf + SecOff, ".text\0\0\0", 8U);
    PutLe32(Buf + SecOff + 8, RawSize);   /* VirtualSize */
    PutLe32(Buf + SecOff + 12, 0x1000U);  /* VirtualAddress */
    PutLe32(Buf + SecOff + 16, RawSize);  /* SizeOfRawData */
    PutLe32(Buf + SecOff + 20, RawOff);   /* PointerToRawData */

    /* Payload bytes in .text */
    memcpy(Buf + RawOff, "LIBERNT_BOOTMGFW_UEFI_IMAGE_V1", 30U);
    return RawOff + RawSize;
}

static size_t BuildEslSha256(uint8_t *Out, size_t Cap, const uint8_t Hash[32])
{
    const uint32_t Total = 28U + 48U;
    if (Cap < Total)
        return 0;
    memset(Out, 0, Total);
    memcpy(Out, CiSbGuidSha256, 16U);
    PutLe32(Out + 16U, Total);
    PutLe32(Out + 20U, 0U);
    PutLe32(Out + 24U, 48U);
    Out[28U] = 0xAA; /* Owner GUID */
    memcpy(Out + 44U, Hash, 32U);
    return Total;
}

static size_t BuildEslX509(uint8_t *Out, size_t Cap, const uint8_t *Der, size_t DerSize)
{
    uint32_t SigSize = (uint32_t)(16U + DerSize);
    uint32_t Total = 28U + SigSize;
    if (Cap < Total)
        return 0;
    memset(Out, 0, Total);
    memcpy(Out, CiSbGuidX509, 16U);
    PutLe32(Out + 16U, Total);
    PutLe32(Out + 20U, 0U);
    PutLe32(Out + 24U, SigSize);
    Out[28U] = 0xBB;
    memcpy(Out + 44U, Der, DerSize);
    return Total;
}

int main(void)
{
    CI_SB_POLICY Policy;
    uint8_t PeBuf[1024];
    uint8_t EslBuf[2048];
    unsigned char Digest[32];
    unsigned char TamperedDigest[32];
    size_t PeSize, EslSize;
    MEM_FILE Mem;

    CiSbPolicyInit(&Policy);
    CHECK(Policy.SetupMode == 1U && Policy.Enforcing == 0U, "starts in SetupMode");

    PeSize = BuildMinimalPe64(PeBuf, sizeof(PeBuf));
    CHECK(PeSize == 0x400U, "built valid PE32+ fixture");
    Mem.Data = PeBuf;
    Mem.Size = PeSize;

    /* 1. Compute real Authenticode SHA-256 digest of bootmgfw.efi fixture */
    CHECK(CiSbVerifyPeImage(&Policy, MemRead, &Mem, PeSize, 1750000000ULL, Digest) == CI_SB_DENIED_UNTRUSTED,
          "untrusted PE denied before enrollment");

    /* 2. Owner PK + KEK enrollment transitions SetupMode -> Enforcing without Microsoft lock-in */
    EslSize = BuildEslX509(EslBuf, sizeof(EslBuf), CiMicrosoftRoot2010, sizeof(CiMicrosoftRoot2010));
    CHECK(EslSize > 0U, "built X509 PK ESL");
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_PK, EslBuf, EslSize) == 1, "enroll owner PK");
    CHECK(Policy.SetupMode == 0U && Policy.Enforcing == 1U && Policy.PkCount == 1U, "PK enables Enforcing");
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_KEK, EslBuf, EslSize) == 1, "enroll owner KEK");

    /* Negative: SHA-256 hash list cannot be enrolled as PK or KEK */
    EslSize = BuildEslSha256(EslBuf, sizeof(EslBuf), Digest);
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_PK, EslBuf, EslSize) == 0, "PK rejects SHA-256 list");
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_KEK, EslBuf, EslSize) == 0, "KEK rejects SHA-256 list");

    /* 3. Enroll owner MOK hash -> valid bootmgfw.efi is ALLOWED */
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_MOK, EslBuf, EslSize) == 1, "enroll owner MOK SHA-256");
    CHECK(CiSbVerifyPeImage(&Policy, MemRead, &Mem, PeSize, 1750000000ULL, NULL) == CI_SB_ALLOWED_MOK_HASH,
          "valid PE allowed via owner MOK");

    /* Negative security test: flip 1 bit in .text -> tampered PE MUST be rejected! */
    PeBuf[0x205] ^= 0x01U;
    CHECK(CiSbVerifyPeImage(&Policy, MemRead, &Mem, PeSize, 1750000000ULL, TamperedDigest) == CI_SB_DENIED_UNTRUSTED,
          "tampered PE rejected");
    CHECK(memcmp(Digest, TamperedDigest, 32U) != 0, "tampered PE digest differs");
    PeBuf[0x205] ^= 0x01U; /* restore */

    /* 4. Enroll same hash in db AND dbx -> dbx revocation MUST take strict precedence! */
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_ALLOWED, EslBuf, EslSize) == 1, "enroll db SHA-256");
    CHECK(CiSbVerifyPeImage(&Policy, MemRead, &Mem, PeSize, 1750000000ULL, NULL) == CI_SB_ALLOWED_DB_HASH,
          "db hash allows image before revocation");
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_FORBIDDEN, EslBuf, EslSize) == 1, "enroll dbx revocation");
    CHECK(CiSbVerifyPeImage(&Policy, MemRead, &Mem, PeSize, 1750000000ULL, NULL) == CI_SB_DENIED_REVOKED,
          "dbx revocation overrides both db and MOK");

    /* 5. Malformed ESL boundary checks (truncated, bad sig size, unknown GUID, bad PE) */
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_ALLOWED, EslBuf, 20U) == 0, "reject truncated ESL");
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_ALLOWED, EslBuf, EslSize - 1U) == 0, "reject clipped ESL");
    EslBuf[0] ^= 0xFFU; /* corrupt GUID */
    CHECK(CiSbLoadSignatureList(&Policy, CI_SB_DB_ALLOWED, EslBuf, EslSize) == 0, "reject unknown GUID");
    {
        uint8_t Junk[64] = { 0 };
        MEM_FILE BadMem = { Junk, sizeof(Junk) };
        CHECK(CiSbVerifyPeImage(&Policy, MemRead, &BadMem, sizeof(Junk), 1750000000ULL, NULL) == CI_SB_DENIED_BAD_PE,
              "reject non-PE image");
    }


    {
        CI_SB_POLICY OwnerPol;
        uint8_t SignedCopy[sizeof(SignedPeNoEku)];
        unsigned char SignedDigest[32];
        MEM_FILE SignedMem;
        MEM_FILE BadEkuMem = { SignedPeBadEku, sizeof(SignedPeBadEku) };

        CiSbPolicyInit(&OwnerPol);
        EslSize = BuildEslX509(EslBuf, sizeof(EslBuf), OwnerDbRootNoEkuDer, sizeof(OwnerDbRootNoEkuDer));
        CHECK(EslSize > 0U, "built owner db X509 ESL without EKU");
        CHECK(CiSbLoadSignatureList(&OwnerPol, CI_SB_DB_ALLOWED, EslBuf, EslSize) == 1,
              "enroll owner db X509 without EKU");

        memcpy(SignedCopy, SignedPeNoEku, sizeof(SignedCopy));
        SignedMem.Data = SignedCopy;
        SignedMem.Size = sizeof(SignedCopy);
        CHECK(CiSbVerifyPeImage(&OwnerPol, MemRead, &SignedMem, sizeof(SignedCopy), 1750000000ULL, SignedDigest) == CI_SB_ALLOWED_DB_CERT,
              "owner db cert without EKU verifies signed PE");

        CHECK(CiVerifyImageWithRoots(MemRead, &SignedMem, sizeof(SignedCopy), 1750000000ULL, NULL, 0) == 0,
              "default Microsoft verification still rejects cert without EKU");

        SignedCopy[0x205] ^= 0x01U;
        CHECK(CiSbVerifyPeImage(&OwnerPol, MemRead, &SignedMem, sizeof(SignedCopy), 1750000000ULL, NULL) == CI_SB_DENIED_UNTRUSTED,
              "1-bit tamper in signed PE rejected");
        SignedCopy[0x205] ^= 0x01U;

        EslSize = BuildEslSha256(EslBuf, sizeof(EslBuf), SignedDigest);
        CHECK(CiSbLoadSignatureList(&OwnerPol, CI_SB_DB_FORBIDDEN, EslBuf, EslSize) == 1,
              "enroll signed PE digest in dbx");
        CHECK(CiSbVerifyPeImage(&OwnerPol, MemRead, &SignedMem, sizeof(SignedCopy), 1750000000ULL, NULL) == CI_SB_DENIED_REVOKED,
              "dbx revocation overrides valid owner db cert");

        CiSbPolicyInit(&OwnerPol);
        EslSize = BuildEslX509(EslBuf, sizeof(EslBuf), OwnerDbRootBadEkuDer, sizeof(OwnerDbRootBadEkuDer));
        CHECK(CiSbLoadSignatureList(&OwnerPol, CI_SB_DB_ALLOWED, EslBuf, EslSize) == 1,
              "enroll owner db X509 with non-codesign EKU");
        CHECK(CiSbVerifyPeImage(&OwnerPol, MemRead, &BadEkuMem, sizeof(SignedPeBadEku), 1750000000ULL, NULL) == CI_SB_DENIED_UNTRUSTED,
              "cert with non-codesign EKU still rejected even in owner db");
    }

    printf("%d checks, %d failures\n", Checks, Failures);
    return Failures ? 1 : 0;
}
