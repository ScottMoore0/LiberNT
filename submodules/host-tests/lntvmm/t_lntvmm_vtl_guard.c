/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open HVCI and Credential Guard VTL0/VTL1 NPT/EPT isolation tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/virt/lntvmm/npt_ept.c"
#include "drivers/virt/lntvmm/vtl_guard.c"

static void RunSuiteForSlatMode(uint32_t IsEpt)
{
    LNTVMM_PT_PAGE *Pool0 = (LNTVMM_PT_PAGE *)calloc(LNTVMM_PT_POOL_PAGES, sizeof(LNTVMM_PT_PAGE));
    LNTVMM_PT_PAGE *Pool1 = (LNTVMM_PT_PAGE *)calloc(LNTVMM_PT_POOL_PAGES, sizeof(LNTVMM_PT_PAGE));
    LNTVMM_SLAT_CTX Slat0, Slat1;
    LNTVMM_VTL_GUARD Guard;
    uint8_t DigestVtl0[32];
    uint8_t DigestVtl1[32];
    uint8_t ZeroDigest[32];
    uint64_t OutHpa = 0;

    HOST_CHECK(Pool0 != NULL && Pool1 != NULL);
    HOST_CHECK(LntVmmSlatInit(&Slat0, Pool0, 0x1000000ULL, IsEpt) == 1);
    HOST_CHECK(LntVmmSlatInit(&Slat1, Pool1, 0x2000000ULL, IsEpt) == 1);

    /* Guard initialization validation: NULL or aliased SLAT tables must fail */
    HOST_CHECK(LntVmmVtlGuardInit(NULL, &Slat0, &Slat1) == 0);
    HOST_CHECK(LntVmmVtlGuardInit(&Guard, &Slat0, &Slat0) == 0);
    HOST_CHECK(LntVmmVtlGuardInit(&Guard, &Slat0, &Slat1) == 1);
    HOST_CHECK(Guard.CurrentVtl == LNTVMM_VTL0);

    memset(DigestVtl0, 0xA1, sizeof(DigestVtl0));
    memset(DigestVtl1, 0x5B, sizeof(DigestVtl1));
    memset(ZeroDigest, 0x00, sizeof(ZeroDigest));

    /* 1. Unsigned code (all-zero digest) or unaligned/overflowing ranges must be rejected */
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, LNTVMM_VTL0, 0x400000ULL, 0x8000000ULL, 0x2000ULL, ZeroDigest) == 0);
    HOST_CHECK(Guard.LastFaultReason == LNTVMM_VTL_FAULT_UNSIGNED_EXEC);
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, LNTVMM_VTL0, 0x400100ULL, 0x8000000ULL, 0x1000ULL, DigestVtl0) == 0);
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, LNTVMM_VTL0, 0xFFFFFFFFFFFFF000ULL, 0x8000000ULL, 0x2000ULL, DigestVtl0) == 0);
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, 2U, 0x400000ULL, 0x8000000ULL, 0x1000ULL, DigestVtl0) == 0);

    /* 2. Lock signed VTL0 kernel .text strictly RX */
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, LNTVMM_VTL0, 0x400000ULL, 0x8000000ULL, 0x2000ULL, DigestVtl0) == 1);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x400000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_NONE);
    HOST_CHECK(OutHpa == 0x8000000ULL);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x401FFFULL, LNTVMM_GPA_READ, &OutHpa) == LNTVMM_VTL_FAULT_NONE);
    HOST_CHECK(OutHpa == 0x8001FFFULL);
    /* Boundary: exact end GPA (0x402000) is unmapped */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x402000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_UNMAPPED);

    /* Negative HVCI test: writing to locked kernel .text or remapping RW/RWX must fault */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x400500ULL, LNTVMM_GPA_WRITE, &OutHpa) == LNTVMM_VTL_FAULT_IMMUTABLE_WR);
    HOST_CHECK(LntVmmVtlMapNormalData(&Guard, 0x401000ULL, 0x9000000ULL, 0x1000ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE) == 0);
    HOST_CHECK(Guard.LastFaultReason == LNTVMM_VTL_FAULT_IMMUTABLE_WR);

    /* 3. Normal kernel data: W+X and unsigned X mappings rejected; RW succeeds but exec faults */
    HOST_CHECK(LntVmmVtlMapNormalData(&Guard, 0x500000ULL, 0xA000000ULL, 0x2000ULL,
                                      LNTVMM_GPA_READ | LNTVMM_GPA_WRITE | LNTVMM_GPA_EXECUTE) == 0);
    HOST_CHECK(Guard.LastFaultReason == LNTVMM_VTL_FAULT_WX_VIOLATION);
    HOST_CHECK(LntVmmVtlMapNormalData(&Guard, 0x500000ULL, 0xA000000ULL, 0x2000ULL,
                                      LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE) == 0);
    HOST_CHECK(Guard.LastFaultReason == LNTVMM_VTL_FAULT_UNSIGNED_EXEC);
    HOST_CHECK(LntVmmVtlMapNormalData(&Guard, 0x500000ULL, 0xA000000ULL, 0x2000ULL,
                                      LNTVMM_GPA_READ | LNTVMM_GPA_WRITE) == 1);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x500000ULL, LNTVMM_GPA_WRITE, &OutHpa) == LNTVMM_VTL_FAULT_NONE);
    HOST_CHECK(OutHpa == 0xA000000ULL);
    /* Negative HVCI test: executing writable kernel data page must fault */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x500000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_UNSIGNED_EXEC);
    HOST_CHECK(LntVmmSlatTranslate(&Slat0, 0x500000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == 0);

    /* 4. Credential Guard VTL1 vault pages: isolated from VTL0 reads/writes/execs, RW-only in VTL1 */
    HOST_CHECK(LntVmmVtlProtectCredentialPages(&Guard, 0x600000ULL, 0xB000000ULL, 0x2000ULL) == 1);
    /* Negative Credential Guard tests: VTL0 cannot read, write, exec, or remap VTL1 secrets */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x600000ULL, LNTVMM_GPA_READ, &OutHpa) == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x600000ULL, LNTVMM_GPA_WRITE, &OutHpa) == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x600000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    HOST_CHECK(LntVmmSlatTranslate(&Slat0, 0x600000ULL, LNTVMM_GPA_READ, &OutHpa) == 0);
    HOST_CHECK(LntVmmVtlMapNormalData(&Guard, 0x601000ULL, 0xC000000ULL, 0x1000ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE) == 0);
    HOST_CHECK(Guard.LastFaultReason == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    /* Positive VTL1 access: VTL1 reads/writes Credential Guard vault, but still cannot execute it */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL1, 0x600123ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE, &OutHpa) == LNTVMM_VTL_FAULT_NONE);
    HOST_CHECK(OutHpa == 0xB000123ULL);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL1, 0x600000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_UNSIGNED_EXEC);

    /* 5. VTL1 secure kernel code + strict hypercall entry gate */
    HOST_CHECK(LntVmmVtlLockSignedCode(&Guard, LNTVMM_VTL1, 0x700000ULL, 0xD000000ULL, 0x1000ULL, DigestVtl1) == 1);
    /* VTL0 cannot read/exec VTL1 secure kernel directly */
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x700000ULL, LNTVMM_GPA_READ, &OutHpa) == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    HOST_CHECK(LntVmmVtlCheckAccess(&Guard, LNTVMM_VTL0, 0x700000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == LNTVMM_VTL_FAULT_VTL1_ISOLATION);
    /* Entry point cannot be set to VTL0 code or credential data */
    HOST_CHECK(LntVmmVtlSetEntryPoint(&Guard, 0x400000ULL) == 0);
    HOST_CHECK(LntVmmVtlSetEntryPoint(&Guard, 0x600000ULL) == 0);
    HOST_CHECK(LntVmmVtlEnterSecureWorld(&Guard, 0x700000ULL) == 0);
    /* Valid entry point enables VTL0 -> VTL1 -> VTL0 transitions; wrong target faults */
    HOST_CHECK(LntVmmVtlSetEntryPoint(&Guard, 0x700080ULL) == 1);
    HOST_CHECK(LntVmmVtlEnterSecureWorld(&Guard, 0x700000ULL) == 0);
    HOST_CHECK(Guard.CurrentVtl == LNTVMM_VTL0);
    HOST_CHECK(LntVmmVtlEnterSecureWorld(&Guard, 0x700080ULL) == 1);
    HOST_CHECK(Guard.CurrentVtl == LNTVMM_VTL1);
    HOST_CHECK(LntVmmVtlEnterSecureWorld(&Guard, 0x700080ULL) == 0);
    HOST_CHECK(LntVmmVtlReturnNormalWorld(&Guard) == 1);
    HOST_CHECK(Guard.CurrentVtl == LNTVMM_VTL0);
    HOST_CHECK(LntVmmVtlReturnNormalWorld(&Guard) == 0);

    /* 6. Setup-failure cleanup guard: exhaust SLAT page pool mid-mapping and verify atomic rollback */
    {
        uint32_t SavedUsed = Slat1.UsedPages;
        uint32_t SavedCount = Guard.RegionCount;
        /* Leave only 1 free page in Slat1 pool so a 4-level map across a fresh PML4 slot fails cleanly */
        Slat1.UsedPages = LNTVMM_PT_POOL_PAGES - 1U;
        HOST_CHECK(LntVmmVtlProtectCredentialPages(&Guard, 0x8000000000ULL, 0xE000000ULL, 0x2000ULL) == 0);
        HOST_CHECK(Guard.RegionCount == SavedCount);
        HOST_CHECK(LntVmmSlatTranslate(&Slat1, 0x8000000000ULL, LNTVMM_GPA_READ, &OutHpa) == 0);
        Slat1.UsedPages = SavedUsed;
    }

    HOST_CHECK(Guard.ViolationCount >= 12U);
    free(Pool0);
    free(Pool1);
}

int main(void)
{
    /* Verify both AMD-V NPT (0) and Intel VT-x EPT (1) */
    RunSuiteForSlatMode(0U);
    RunSuiteForSlatMode(1U);
    return HOST_CHECK_DONE();
}
