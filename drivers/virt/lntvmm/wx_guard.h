/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open-standards NPT/EPT W^X kernel code-integrity page guard
 */

#ifndef _LNTVMM_WX_GUARD_H_
#define _LNTVMM_WX_GUARD_H_

#include <stdint.h>
#include <stddef.h>
#include "npt_ept.h"

#define LNTVMM_WX_MAX_REGIONS 32U

typedef struct _LNTVMM_WX_CODE_REGION
{
    uint32_t Active;
    uint32_t Locked;
    uint64_t BaseGpa;
    uint64_t Length;
} LNTVMM_WX_CODE_REGION;

typedef struct _LNTVMM_WX_GUARD
{
    uint32_t Enabled;
    uint32_t ViolationCount;
    LNTVMM_WX_CODE_REGION Regions[LNTVMM_WX_MAX_REGIONS];
} LNTVMM_WX_GUARD;

void LntVmmWxGuardInit(LNTVMM_WX_GUARD *Guard);
int LntVmmWxLockCodeRegion(LNTVMM_WX_GUARD *Guard, LNTVMM_SLAT_CTX *Slat,
                           uint64_t BaseGpa, uint64_t BaseHpa, uint64_t Length);
int LntVmmWxValidateMapRequest(LNTVMM_WX_GUARD *Guard, uint64_t Gpa, uint32_t AccessFlags);
int LntVmmWxCheckPageAccess(LNTVMM_WX_GUARD *Guard, uint64_t Gpa, uint32_t AccessFlags);

#endif /* _LNTVMM_WX_GUARD_H_ */
