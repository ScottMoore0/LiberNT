/*
 * PROJECT:     LiberNT Code Integrity (UEFI Secure Boot PK/KEK/db/dbx/MOK)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Owner-controlled UEFI Secure Boot signature list parser and PE trust-chain verifier
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LIBERNT_CI_SECUREBOOT_H_
#define _LIBERNT_CI_SECUREBOOT_H_

#include <stddef.h>
#include <stdint.h>
#include <libernt/ci.h>

#define CI_SB_MAX_HASHES            64U
#define CI_SB_MAX_ROOTS             16U

#define CI_SB_RESULT_INVALID        0
#define CI_SB_ALLOWED_DB_HASH       1
#define CI_SB_ALLOWED_MOK_HASH      2
#define CI_SB_ALLOWED_DB_CERT       3
#define CI_SB_ALLOWED_MOK_CERT      4
#define CI_SB_DENIED_REVOKED        (-1)
#define CI_SB_DENIED_UNTRUSTED      (-2)
#define CI_SB_DENIED_BAD_PE         (-3)

#define CI_SB_DB_PK                 1U
#define CI_SB_DB_KEK                2U
#define CI_SB_DB_ALLOWED            3U
#define CI_SB_DB_FORBIDDEN          4U
#define CI_SB_DB_MOK                5U

typedef struct _CI_SB_POLICY
{
    uint32_t SetupMode;
    uint32_t Enforcing;
    uint32_t PkCount;
    uint32_t KekCount;
    uint32_t DbHashCount;
    uint32_t DbxHashCount;
    uint32_t MokHashCount;
    uint32_t DbRootCount;
    uint32_t MokRootCount;
    unsigned char DbHashes[CI_SB_MAX_HASHES][32];
    unsigned char DbxHashes[CI_SB_MAX_HASHES][32];
    unsigned char MokHashes[CI_SB_MAX_HASHES][32];
    CI_TRUST_ROOT PkRoots[CI_SB_MAX_ROOTS];
    CI_TRUST_ROOT KekRoots[CI_SB_MAX_ROOTS];
    CI_TRUST_ROOT DbRoots[CI_SB_MAX_ROOTS];
    CI_TRUST_ROOT MokRoots[CI_SB_MAX_ROOTS];
} CI_SB_POLICY;

void CiSbPolicyInit(CI_SB_POLICY *Policy);

int CiSbLoadSignatureList(CI_SB_POLICY *Policy,
                          uint32_t TargetDb,
                          const uint8_t *EslData,
                          size_t EslSize);

int CiSbVerifyPeImage(const CI_SB_POLICY *Policy,
                      CI_READ_FILE Read,
                      void *Context,
                      uint64_t Size,
                      uint64_t Now,
                      unsigned char DigestOut[32]);

#endif /* _LIBERNT_CI_SECUREBOOT_H_ */
