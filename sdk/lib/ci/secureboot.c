/*
 * PROJECT:     LiberNT Code Integrity (UEFI Secure Boot PK/KEK/db/dbx/MOK)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Owner-controlled UEFI Secure Boot signature list parser and PE trust-chain verifier
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "secureboot.h"

/* UEFI 2.10 Section 32.4.1 Signature Type GUIDs (little-endian wire format) */
static const uint8_t CiSbGuidSha256[16] = {
    0x26, 0x16, 0xc4, 0xc1, 0x4c, 0x50, 0x92, 0x40,
    0xac, 0xa9, 0x41, 0xf9, 0x36, 0x93, 0x43, 0x28
};

static const uint8_t CiSbGuidX509[16] = {
    0xa1, 0x59, 0xc0, 0xa5, 0xe4, 0x94, 0xa7, 0x4a,
    0x87, 0xb5, 0xab, 0x15, 0x5c, 0x2b, 0xf0, 0x72
};

static uint32_t ReadLe32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int AppendHash(unsigned char (*Table)[32], uint32_t *Count, const uint8_t Hash[32])
{
    if (*Count >= CI_SB_MAX_HASHES)
        return 0;
    memcpy(Table[*Count], Hash, 32U);
    (*Count)++;
    return 1;
}

static int AppendRoot(CI_TRUST_ROOT *Table, uint32_t *Count, const uint8_t *Der, size_t DerSize)
{
    if (*Count >= CI_SB_MAX_ROOTS || !Der || DerSize == 0U)
        return 0;
    Table[*Count].Der = Der;
    Table[*Count].Size = DerSize;
    (*Count)++;
    return 1;
}

void CiSbPolicyInit(CI_SB_POLICY *Policy)
{
    if (!Policy)
        return;
    memset(Policy, 0, sizeof(*Policy));
    Policy->SetupMode = 1U;
    Policy->Enforcing = 0U;
}

int CiSbLoadSignatureList(CI_SB_POLICY *Policy,
                          uint32_t TargetDb,
                          const uint8_t *EslData,
                          size_t EslSize)
{
    size_t Pos = 0;
    uint32_t Added = 0;

    if (!Policy || !EslData || EslSize < 28U)
        return 0;

    if (TargetDb != CI_SB_DB_PK &&
        TargetDb != CI_SB_DB_KEK &&
        TargetDb != CI_SB_DB_ALLOWED &&
        TargetDb != CI_SB_DB_FORBIDDEN &&
        TargetDb != CI_SB_DB_MOK)
    {
        return 0;
    }

    while (Pos < EslSize)
    {
        uint32_t ListSize, HeaderSize, SigSize;
        const uint8_t *TypeGuid;
        size_t EntriesOff, EntriesLen, EntryPos;
        int IsSha256, IsX509;

        if (EslSize - Pos < 28U)
            return 0;

        TypeGuid = EslData + Pos;
        ListSize = ReadLe32(EslData + Pos + 16U);
        HeaderSize = ReadLe32(EslData + Pos + 20U);
        SigSize = ReadLe32(EslData + Pos + 24U);

        if (ListSize < 28U || (size_t)ListSize > EslSize - Pos)
            return 0;
        if ((size_t)HeaderSize > (size_t)ListSize - 28U)
            return 0;
        if (SigSize <= 16U)
            return 0;

        EntriesOff = Pos + 28U + (size_t)HeaderSize;
        EntriesLen = (size_t)ListSize - 28U - (size_t)HeaderSize;
        if (EntriesLen == 0U || (EntriesLen % (size_t)SigSize) != 0U)
            return 0;

        IsSha256 = (memcmp(TypeGuid, CiSbGuidSha256, 16U) == 0);
        IsX509 = (memcmp(TypeGuid, CiSbGuidX509, 16U) == 0);
        if (!IsSha256 && !IsX509)
            return 0;

        if (IsSha256 && SigSize != 48U) /* 16-byte SignatureOwner GUID + 32-byte SHA-256 */
            return 0;

        /* PK and KEK must be X.509 certificates, not raw image hashes */
        if ((TargetDb == CI_SB_DB_PK || TargetDb == CI_SB_DB_KEK) && !IsX509)
            return 0;

        for (EntryPos = 0; EntryPos < EntriesLen; EntryPos += (size_t)SigSize)
        {
            const uint8_t *Payload = EslData + EntriesOff + EntryPos + 16U;
            size_t PayloadSize = (size_t)SigSize - 16U;

            if (IsSha256)
            {
                if (TargetDb == CI_SB_DB_ALLOWED)
                {
                    if (!AppendHash(Policy->DbHashes, &Policy->DbHashCount, Payload))
                        return 0;
                }
                else if (TargetDb == CI_SB_DB_FORBIDDEN)
                {
                    if (!AppendHash(Policy->DbxHashes, &Policy->DbxHashCount, Payload))
                        return 0;
                }
                else if (TargetDb == CI_SB_DB_MOK)
                {
                    if (!AppendHash(Policy->MokHashes, &Policy->MokHashCount, Payload))
                        return 0;
                }
                else
                {
                    return 0;
                }
            }
            else
            {
                if (TargetDb == CI_SB_DB_PK)
                {
                    if (!AppendRoot(Policy->PkRoots, &Policy->PkCount, Payload, PayloadSize))
                        return 0;
                    Policy->SetupMode = 0U;
                    Policy->Enforcing = 1U;
                }
                else if (TargetDb == CI_SB_DB_KEK)
                {
                    if (!AppendRoot(Policy->KekRoots, &Policy->KekCount, Payload, PayloadSize))
                        return 0;
                }
                else if (TargetDb == CI_SB_DB_ALLOWED)
                {
                    if (!AppendRoot(Policy->DbRoots, &Policy->DbRootCount, Payload, PayloadSize))
                        return 0;
                }
                else if (TargetDb == CI_SB_DB_MOK)
                {
                    if (!AppendRoot(Policy->MokRoots, &Policy->MokRootCount, Payload, PayloadSize))
                        return 0;
                }
                else
                {
                    return 0;
                }
            }
            Added++;
        }

        Pos += (size_t)ListSize;
    }

    return Added > 0U ? 1 : 0;
}

int CiSbVerifyPeImage(const CI_SB_POLICY *Policy,
                      CI_READ_FILE Read,
                      void *Context,
                      uint64_t Size,
                      uint64_t Now,
                      unsigned char DigestOut[32])
{
    unsigned char DigestBuf[64];

    if (DigestOut)
        memset(DigestOut, 0, 32U);
    if (!Policy || !Read || Size < 64ULL)
        return CI_SB_RESULT_INVALID;

    memset(DigestBuf, 0, sizeof(DigestBuf));
    if (!CiImageDigest(Read, Context, Size, 0, DigestBuf))
        return CI_SB_DENIED_BAD_PE;

    if (DigestOut)
        memcpy(DigestOut, DigestBuf, 32U);

    /* 1. dbx revocation ALWAYS takes strict precedence over db and MOK */
    if (Policy->DbxHashCount > 0U &&
        CiDigestInAllowlist(DigestBuf, Policy->DbxHashes, Policy->DbxHashCount))
    {
        return CI_SB_DENIED_REVOKED;
    }

    /* 2. Exact SHA-256 allowlist match in db or owner MOK */
    if (Policy->DbHashCount > 0U &&
        CiDigestInAllowlist(DigestBuf, Policy->DbHashes, Policy->DbHashCount))
    {
        return CI_SB_ALLOWED_DB_HASH;
    }

    if (Policy->MokHashCount > 0U &&
        CiDigestInAllowlist(DigestBuf, Policy->MokHashes, Policy->MokHashCount))
    {
        return CI_SB_ALLOWED_MOK_HASH;
    }

    /* 3. Authenticode X.509 signature chain verification against db roots or owner MOK roots */
    if (Policy->DbRootCount > 0U &&
        CiVerifyImageWithRoots(Read, Context, Size, Now, Policy->DbRoots, Policy->DbRootCount))
    {
        return CI_SB_ALLOWED_DB_CERT;
    }

    if (Policy->MokRootCount > 0U &&
        CiVerifyImageWithRoots(Read, Context, Size, Now, Policy->MokRoots, Policy->MokRootCount))
    {
        return CI_SB_ALLOWED_MOK_CERT;
    }

    return CI_SB_DENIED_UNTRUSTED;
}
