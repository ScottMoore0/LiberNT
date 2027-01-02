/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open HVCI and Credential Guard VTL0/VTL1 NPT/EPT W^X memory isolation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "vtl_guard.h"

static void RecordFault(LNTVMM_VTL_GUARD *Guard, uint32_t Reason, uint32_t CallerVtl, uint64_t Gpa)
{
    if (!Guard)
        return;
    Guard->ViolationCount++;
    Guard->LastFaultReason = Reason;
    Guard->LastFaultVtl = CallerVtl;
    Guard->LastFaultGpa = Gpa;
}

static int IsAlignedRange(uint64_t BaseGpa, uint64_t BaseHpa, uint64_t Length)
{
    if (Length == 0ULL)
        return 0;
    if ((BaseGpa & (LNTVMM_PAGE_SIZE - 1ULL)) != 0ULL)
        return 0;
    if ((BaseHpa & (LNTVMM_PAGE_SIZE - 1ULL)) != 0ULL)
        return 0;
    if ((Length & (LNTVMM_PAGE_SIZE - 1ULL)) != 0ULL)
        return 0;
    if (BaseGpa + Length < BaseGpa || BaseHpa + Length < BaseHpa)
        return 0;
    return 1;
}

static int IsNonZeroDigest(const uint8_t Digest[32])
{
    size_t i;
    uint8_t Acc = 0U;

    if (!Digest)
        return 0;
    for (i = 0; i < 32U; ++i)
        Acc |= Digest[i];
    return Acc != 0U;
}

static int RangesOverlap(uint64_t StartA, uint64_t LenA, uint64_t StartB, uint64_t LenB)
{
    uint64_t EndA = StartA + LenA;
    uint64_t EndB = StartB + LenB;
    return (StartA < EndB) && (StartB < EndA);
}

static const LNTVMM_VTL_REGION *FindRegionContaining(const LNTVMM_VTL_GUARD *Guard, uint64_t Gpa)
{
    uint32_t i;

    for (i = 0; i < LNTVMM_VTL_MAX_REGIONS; ++i)
    {
        if (Guard->Regions[i].Active)
        {
            uint64_t Start = Guard->Regions[i].BaseGpa;
            uint64_t End = Start + Guard->Regions[i].Length;
            if (Gpa >= Start && Gpa < End)
                return &Guard->Regions[i];
        }
    }
    return NULL;
}

static const LNTVMM_VTL_REGION *FindRegionOverlapping(const LNTVMM_VTL_GUARD *Guard,
                                                      uint64_t BaseGpa,
                                                      uint64_t Length)
{
    uint32_t i;

    for (i = 0; i < LNTVMM_VTL_MAX_REGIONS; ++i)
    {
        if (Guard->Regions[i].Active &&
            RangesOverlap(BaseGpa, Length, Guard->Regions[i].BaseGpa, Guard->Regions[i].Length))
        {
            return &Guard->Regions[i];
        }
    }
    return NULL;
}

static int AllocRegionSlot(const LNTVMM_VTL_GUARD *Guard)
{
    uint32_t i;
    for (i = 0; i < LNTVMM_VTL_MAX_REGIONS; ++i)
    {
        if (!Guard->Regions[i].Active)
            return (int)i;
    }
    return -1;
}

static void UnmapRange(LNTVMM_SLAT_CTX *Slat, uint64_t BaseGpa, uint64_t Length)
{
    uint64_t Off;
    if (!Slat)
        return;
    for (Off = 0; Off < Length; Off += LNTVMM_PAGE_SIZE)
        (void)LntVmmSlatUnmapPage(Slat, BaseGpa + Off);
}

int LntVmmVtlGuardInit(LNTVMM_VTL_GUARD *Guard,
                       LNTVMM_SLAT_CTX *Vtl0Slat,
                       LNTVMM_SLAT_CTX *Vtl1Slat)
{
    if (!Guard || !Vtl0Slat || !Vtl1Slat || Vtl0Slat == Vtl1Slat)
        return 0;

    memset(Guard, 0, sizeof(*Guard));
    Guard->Enabled = 1U;
    Guard->CurrentVtl = LNTVMM_VTL0;
    Guard->Vtl0Slat = Vtl0Slat;
    Guard->Vtl1Slat = Vtl1Slat;
    return 1;
}

int LntVmmVtlLockSignedCode(LNTVMM_VTL_GUARD *Guard,
                            uint32_t OwnerVtl,
                            uint64_t BaseGpa,
                            uint64_t BaseHpa,
                            uint64_t Length,
                            const uint8_t CodeDigest[32])
{
    int Slot;
    uint64_t Off;
    uint32_t Kind;

    if (!Guard || !Guard->Enabled || !Guard->Vtl0Slat || !Guard->Vtl1Slat)
        return 0;
    if (OwnerVtl != LNTVMM_VTL0 && OwnerVtl != LNTVMM_VTL1)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_BAD_PARAM, OwnerVtl, BaseGpa);
        return 0;
    }
    if (!IsAlignedRange(BaseGpa, BaseHpa, Length))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_BAD_PARAM, OwnerVtl, BaseGpa);
        return 0;
    }
    if (!IsNonZeroDigest(CodeDigest))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_UNSIGNED_EXEC, OwnerVtl, BaseGpa);
        return 0;
    }
    if (FindRegionOverlapping(Guard, BaseGpa, Length) != NULL)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_IMMUTABLE_WR, OwnerVtl, BaseGpa);
        return 0;
    }

    Slot = AllocRegionSlot(Guard);
    if (Slot < 0)
        return 0;

    for (Off = 0; Off < Length; Off += LNTVMM_PAGE_SIZE)
    {
        if (!LntVmmSlatMapPage(Guard->Vtl1Slat, BaseGpa + Off, BaseHpa + Off,
                               LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE))
        {
            UnmapRange(Guard->Vtl1Slat, BaseGpa, Off);
            if (OwnerVtl == LNTVMM_VTL0)
                UnmapRange(Guard->Vtl0Slat, BaseGpa, Off);
            return 0;
        }
        if (OwnerVtl == LNTVMM_VTL0)
        {
            if (!LntVmmSlatMapPage(Guard->Vtl0Slat, BaseGpa + Off, BaseHpa + Off,
                                   LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE))
            {
                UnmapRange(Guard->Vtl1Slat, BaseGpa, Off + LNTVMM_PAGE_SIZE);
                UnmapRange(Guard->Vtl0Slat, BaseGpa, Off);
                return 0;
            }
        }
        else
        {
            (void)LntVmmSlatUnmapPage(Guard->Vtl0Slat, BaseGpa + Off);
        }
    }

    Kind = (OwnerVtl == LNTVMM_VTL1) ? LNTVMM_VTL_REGION_SECURE_CODE : LNTVMM_VTL_REGION_CODE_SIGNED;
    Guard->Regions[Slot].Active = 1U;
    Guard->Regions[Slot].OwnerVtl = OwnerVtl;
    Guard->Regions[Slot].Kind = Kind;
    Guard->Regions[Slot].BaseGpa = BaseGpa;
    Guard->Regions[Slot].BaseHpa = BaseHpa;
    Guard->Regions[Slot].Length = Length;
    memcpy(Guard->Regions[Slot].CodeDigest, CodeDigest, 32U);
    Guard->RegionCount++;
    return 1;
}

int LntVmmVtlProtectCredentialPages(LNTVMM_VTL_GUARD *Guard,
                                    uint64_t BaseGpa,
                                    uint64_t BaseHpa,
                                    uint64_t Length)
{
    int Slot;
    uint64_t Off;

    if (!Guard || !Guard->Enabled || !Guard->Vtl0Slat || !Guard->Vtl1Slat)
        return 0;
    if (!IsAlignedRange(BaseGpa, BaseHpa, Length))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_BAD_PARAM, LNTVMM_VTL1, BaseGpa);
        return 0;
    }
    if (FindRegionOverlapping(Guard, BaseGpa, Length) != NULL)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_VTL1_ISOLATION, LNTVMM_VTL1, BaseGpa);
        return 0;
    }

    Slot = AllocRegionSlot(Guard);
    if (Slot < 0)
        return 0;

    /* Credential vault pages are strictly VTL1 Read+Write (NX), never mapped into VTL0 */
    for (Off = 0; Off < Length; Off += LNTVMM_PAGE_SIZE)
    {
        if (!LntVmmSlatMapPage(Guard->Vtl1Slat, BaseGpa + Off, BaseHpa + Off,
                               LNTVMM_GPA_READ | LNTVMM_GPA_WRITE))
        {
            UnmapRange(Guard->Vtl1Slat, BaseGpa, Off);
            return 0;
        }
        (void)LntVmmSlatUnmapPage(Guard->Vtl0Slat, BaseGpa + Off);
    }

    Guard->Regions[Slot].Active = 1U;
    Guard->Regions[Slot].OwnerVtl = LNTVMM_VTL1;
    Guard->Regions[Slot].Kind = LNTVMM_VTL_REGION_CRED_SECRET;
    Guard->Regions[Slot].BaseGpa = BaseGpa;
    Guard->Regions[Slot].BaseHpa = BaseHpa;
    Guard->Regions[Slot].Length = Length;
    memset(Guard->Regions[Slot].CodeDigest, 0, 32U);
    Guard->RegionCount++;
    return 1;
}

int LntVmmVtlMapNormalData(LNTVMM_VTL_GUARD *Guard,
                           uint64_t BaseGpa,
                           uint64_t BaseHpa,
                           uint64_t Length,
                           uint32_t AccessFlags)
{
    const LNTVMM_VTL_REGION *Existing;
    int Slot;
    uint64_t Off;

    if (!Guard || !Guard->Enabled || !Guard->Vtl0Slat || !Guard->Vtl1Slat)
        return 0;
    if (!IsAlignedRange(BaseGpa, BaseHpa, Length) ||
        (AccessFlags & (LNTVMM_GPA_READ | LNTVMM_GPA_WRITE | LNTVMM_GPA_EXECUTE)) == 0U)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_BAD_PARAM, LNTVMM_VTL0, BaseGpa);
        return 0;
    }

    /* Strict HVCI: reject W+X and any unsigned execute mapping */
    if ((AccessFlags & LNTVMM_GPA_WRITE) && (AccessFlags & LNTVMM_GPA_EXECUTE))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_WX_VIOLATION, LNTVMM_VTL0, BaseGpa);
        return 0;
    }
    if (AccessFlags & LNTVMM_GPA_EXECUTE)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_UNSIGNED_EXEC, LNTVMM_VTL0, BaseGpa);
        return 0;
    }

    Existing = FindRegionOverlapping(Guard, BaseGpa, Length);
    if (Existing != NULL)
    {
        uint32_t Reason = (Existing->OwnerVtl == LNTVMM_VTL1)
                              ? LNTVMM_VTL_FAULT_VTL1_ISOLATION
                              : LNTVMM_VTL_FAULT_IMMUTABLE_WR;
        RecordFault(Guard, Reason, LNTVMM_VTL0, BaseGpa);
        return 0;
    }

    Slot = AllocRegionSlot(Guard);
    if (Slot < 0)
        return 0;

    for (Off = 0; Off < Length; Off += LNTVMM_PAGE_SIZE)
    {
        if (!LntVmmSlatMapPage(Guard->Vtl0Slat, BaseGpa + Off, BaseHpa + Off, AccessFlags))
        {
            UnmapRange(Guard->Vtl0Slat, BaseGpa, Off);
            return 0;
        }
    }

    Guard->Regions[Slot].Active = 1U;
    Guard->Regions[Slot].OwnerVtl = LNTVMM_VTL0;
    Guard->Regions[Slot].Kind = LNTVMM_VTL_REGION_NORMAL_DATA;
    Guard->Regions[Slot].BaseGpa = BaseGpa;
    Guard->Regions[Slot].BaseHpa = BaseHpa;
    Guard->Regions[Slot].Length = Length;
    memset(Guard->Regions[Slot].CodeDigest, 0, 32U);
    Guard->RegionCount++;
    return 1;
}

uint32_t LntVmmVtlCheckAccess(LNTVMM_VTL_GUARD *Guard,
                              uint32_t CallerVtl,
                              uint64_t Gpa,
                              uint32_t AccessFlags,
                              uint64_t *HpaOut)
{
    const LNTVMM_VTL_REGION *Region;
    const LNTVMM_SLAT_CTX *Slat;

    if (HpaOut)
        *HpaOut = 0ULL;
    if (!Guard || !Guard->Enabled || (CallerVtl != LNTVMM_VTL0 && CallerVtl != LNTVMM_VTL1))
        return LNTVMM_VTL_FAULT_BAD_PARAM;
    if ((AccessFlags & (LNTVMM_GPA_READ | LNTVMM_GPA_WRITE | LNTVMM_GPA_EXECUTE)) == 0U)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_BAD_PARAM, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_BAD_PARAM;
    }
    if ((AccessFlags & LNTVMM_GPA_WRITE) && (AccessFlags & LNTVMM_GPA_EXECUTE))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_WX_VIOLATION, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_WX_VIOLATION;
    }

    Region = FindRegionContaining(Guard, Gpa);
    if (!Region)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_UNMAPPED, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_UNMAPPED;
    }

    /* VTL1 pages are strictly isolated from VTL0 (read, write, or execute all fault) */
    if (Region->OwnerVtl == LNTVMM_VTL1 && CallerVtl == LNTVMM_VTL0)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_VTL1_ISOLATION, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_VTL1_ISOLATION;
    }

    if (Region->Kind == LNTVMM_VTL_REGION_CODE_SIGNED ||
        Region->Kind == LNTVMM_VTL_REGION_SECURE_CODE)
    {
        if (AccessFlags & LNTVMM_GPA_WRITE)
        {
            RecordFault(Guard, LNTVMM_VTL_FAULT_IMMUTABLE_WR, CallerVtl, Gpa);
            return LNTVMM_VTL_FAULT_IMMUTABLE_WR;
        }
    }
    else if (AccessFlags & LNTVMM_GPA_EXECUTE)
    {
        /* Normal data and credential vault pages are strictly non-executable */
        RecordFault(Guard, LNTVMM_VTL_FAULT_UNSIGNED_EXEC, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_UNSIGNED_EXEC;
    }

    Slat = (CallerVtl == LNTVMM_VTL1) ? Guard->Vtl1Slat : Guard->Vtl0Slat;
    if (!LntVmmSlatTranslate(Slat, Gpa, AccessFlags, HpaOut))
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_UNMAPPED, CallerVtl, Gpa);
        return LNTVMM_VTL_FAULT_UNMAPPED;
    }

    return LNTVMM_VTL_FAULT_NONE;
}

int LntVmmVtlSetEntryPoint(LNTVMM_VTL_GUARD *Guard, uint64_t SecureEntryGpa)
{
    const LNTVMM_VTL_REGION *Region;

    if (!Guard || !Guard->Enabled)
        return 0;

    Region = FindRegionContaining(Guard, SecureEntryGpa);
    if (!Region || Region->OwnerVtl != LNTVMM_VTL1 || Region->Kind != LNTVMM_VTL_REGION_SECURE_CODE)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_INVALID_ENTRY, LNTVMM_VTL1, SecureEntryGpa);
        return 0;
    }

    Guard->SecureEntryGpa = SecureEntryGpa;
    Guard->SecureEntryConfigured = 1U;
    return 1;
}

int LntVmmVtlEnterSecureWorld(LNTVMM_VTL_GUARD *Guard, uint64_t TargetGpa)
{
    uint64_t Hpa = 0;

    if (!Guard || !Guard->Enabled || !Guard->SecureEntryConfigured)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_INVALID_ENTRY, LNTVMM_VTL0, TargetGpa);
        return 0;
    }
    if (Guard->CurrentVtl != LNTVMM_VTL0 || TargetGpa != Guard->SecureEntryGpa)
    {
        RecordFault(Guard, LNTVMM_VTL_FAULT_INVALID_ENTRY, Guard->CurrentVtl, TargetGpa);
        return 0;
    }
    if (LntVmmVtlCheckAccess(Guard, LNTVMM_VTL1, TargetGpa, LNTVMM_GPA_EXECUTE, &Hpa) != LNTVMM_VTL_FAULT_NONE)
        return 0;

    Guard->CurrentVtl = LNTVMM_VTL1;
    return 1;
}

int LntVmmVtlReturnNormalWorld(LNTVMM_VTL_GUARD *Guard)
{
    if (!Guard || !Guard->Enabled || Guard->CurrentVtl != LNTVMM_VTL1)
        return 0;
    Guard->CurrentVtl = LNTVMM_VTL0;
    return 1;
}
