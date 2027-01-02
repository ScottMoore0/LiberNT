/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open HVCI and Credential Guard VTL0/VTL1 NPT/EPT W^X memory isolation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVMM_VTL_GUARD_H_
#define _LNTVMM_VTL_GUARD_H_

#include <stdint.h>
#include <stddef.h>
#include "npt_ept.h"

#define LNTVMM_VTL0                     0U
#define LNTVMM_VTL1                     1U
#define LNTVMM_VTL_MAX_REGIONS          64U

#define LNTVMM_VTL_REGION_CODE_SIGNED   0x01U
#define LNTVMM_VTL_REGION_CRED_SECRET   0x02U
#define LNTVMM_VTL_REGION_SECURE_CODE   0x04U
#define LNTVMM_VTL_REGION_NORMAL_DATA   0x08U

#define LNTVMM_VTL_FAULT_NONE           0U
#define LNTVMM_VTL_FAULT_WX_VIOLATION   1U
#define LNTVMM_VTL_FAULT_UNSIGNED_EXEC  2U
#define LNTVMM_VTL_FAULT_VTL1_ISOLATION 3U
#define LNTVMM_VTL_FAULT_IMMUTABLE_WR   4U
#define LNTVMM_VTL_FAULT_INVALID_ENTRY  5U
#define LNTVMM_VTL_FAULT_UNMAPPED       6U
#define LNTVMM_VTL_FAULT_BAD_PARAM      7U

typedef struct _LNTVMM_VTL_REGION
{
    uint32_t Active;
    uint32_t OwnerVtl;
    uint32_t Kind;
    uint32_t Reserved;
    uint64_t BaseGpa;
    uint64_t BaseHpa;
    uint64_t Length;
    uint8_t  CodeDigest[32];
} LNTVMM_VTL_REGION;

typedef struct _LNTVMM_VTL_GUARD
{
    uint32_t Enabled;
    uint32_t CurrentVtl;
    uint32_t RegionCount;
    uint32_t ViolationCount;
    uint32_t LastFaultReason;
    uint32_t LastFaultVtl;
    uint64_t LastFaultGpa;
    uint64_t SecureEntryGpa;
    uint32_t SecureEntryConfigured;
    uint32_t Reserved;
    LNTVMM_SLAT_CTX *Vtl0Slat;
    LNTVMM_SLAT_CTX *Vtl1Slat;
    LNTVMM_VTL_REGION Regions[LNTVMM_VTL_MAX_REGIONS];
} LNTVMM_VTL_GUARD;

int LntVmmVtlGuardInit(LNTVMM_VTL_GUARD *Guard,
                       LNTVMM_SLAT_CTX *Vtl0Slat,
                       LNTVMM_SLAT_CTX *Vtl1Slat);

int LntVmmVtlLockSignedCode(LNTVMM_VTL_GUARD *Guard,
                            uint32_t OwnerVtl,
                            uint64_t BaseGpa,
                            uint64_t BaseHpa,
                            uint64_t Length,
                            const uint8_t CodeDigest[32]);

int LntVmmVtlProtectCredentialPages(LNTVMM_VTL_GUARD *Guard,
                                    uint64_t BaseGpa,
                                    uint64_t BaseHpa,
                                    uint64_t Length);

int LntVmmVtlMapNormalData(LNTVMM_VTL_GUARD *Guard,
                           uint64_t BaseGpa,
                           uint64_t BaseHpa,
                           uint64_t Length,
                           uint32_t AccessFlags);

uint32_t LntVmmVtlCheckAccess(LNTVMM_VTL_GUARD *Guard,
                              uint32_t CallerVtl,
                              uint64_t Gpa,
                              uint32_t AccessFlags,
                              uint64_t *HpaOut);

int LntVmmVtlSetEntryPoint(LNTVMM_VTL_GUARD *Guard, uint64_t SecureEntryGpa);
int LntVmmVtlEnterSecureWorld(LNTVMM_VTL_GUARD *Guard, uint64_t TargetGpa);
int LntVmmVtlReturnNormalWorld(LNTVMM_VTL_GUARD *Guard);

#endif /* _LNTVMM_VTL_GUARD_H_ */
