/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify 4-level AMD-V NPT / Intel VT-x EPT page tables and exact VMCB architectural layout
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define HOSTWDK_BUILD 1
#include "drivers/virt/lntvmm/vmm_core.c"
#include "drivers/virt/lntvmm/arch_amd64.c"
#include "drivers/virt/lntvmm/npt_ept.c"
#include <hostcheck.h>

static LNTVMM_PT_PAGE TestPool[LNTVMM_PT_POOL_PAGES];

int main(void)
{
    LNTVMM_SLAT_CTX Npt, Ept;
    uint64_t Hpa = 0;

    /* 1. Exact AMD APM Vol 2 Appendix B VMCB byte offsets */
    HOST_CHECK(sizeof(AMD_VMCB) == 4096);
    HOST_CHECK(offsetof(AMD_VMCB, InterceptMisc1) == 0x00C);
    HOST_CHECK(offsetof(AMD_VMCB, GuestAsid) == 0x058);
    HOST_CHECK(offsetof(AMD_VMCB, ExitCode) == 0x070);
    HOST_CHECK(offsetof(AMD_VMCB, NpEnable) == 0x090);
    HOST_CHECK(offsetof(AMD_VMCB, NCr3) == 0x0B0);
    HOST_CHECK(offsetof(AMD_VMCB, NextRip) == 0x0C8);
    HOST_CHECK(offsetof(AMD_VMCB, Es) == 0x400);
    HOST_CHECK(offsetof(AMD_VMCB, Cpl) == 0x4CB);
    HOST_CHECK(offsetof(AMD_VMCB, Efer) == 0x4D0);
    HOST_CHECK(offsetof(AMD_VMCB, Cr0) == 0x558);
    HOST_CHECK(offsetof(AMD_VMCB, Rflags) == 0x570);
    HOST_CHECK(offsetof(AMD_VMCB, Rip) == 0x578);
    HOST_CHECK(offsetof(AMD_VMCB, Rsp) == 0x5D8);
    HOST_CHECK(offsetof(AMD_VMCB, Rax) == 0x5F8);

    /* 2. 4-level AMD-V NPT page table map / translate / NX / RW / unmap */
    HOST_CHECK(LntVmmSlatInit(&Npt, TestPool, 0x10000000ULL, 0) == 1);
    HOST_CHECK(LntVmmSlatMapPage(&Npt, 0x0000000100203000ULL, 0x0000000200500000ULL,
                                 LNTVMM_GPA_READ | LNTVMM_GPA_WRITE) == 1);
    HOST_CHECK(LntVmmSlatTranslate(&Npt, 0x0000000100203456ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE, &Hpa) == 1);
    HOST_CHECK(Hpa == 0x0000000200500456ULL);
    /* NX blocks execute */
    HOST_CHECK(LntVmmSlatTranslate(&Npt, 0x0000000100203456ULL, LNTVMM_GPA_EXECUTE, &Hpa) == 0);
    HOST_CHECK(LntVmmSlatUnmapPage(&Npt, 0x0000000100203000ULL) == 1);
    HOST_CHECK(LntVmmSlatTranslate(&Npt, 0x0000000100203456ULL, LNTVMM_GPA_READ, &Hpa) == 0);

    /* 3. 4-level Intel VT-x EPT page table + EPTP encoding */
    HOST_CHECK(LntVmmSlatInit(&Ept, TestPool, 0x20000000ULL, 1) == 1);
    HOST_CHECK(LntVmmSlatBuildEptp(&Ept) == (0x20000000ULL | (3ULL << 3) | 6ULL));
    HOST_CHECK(LntVmmSlatMapPage(&Ept, 0x0000000000100000ULL, 0x0000000080000000ULL,
                                 LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE) == 1);
    HOST_CHECK(LntVmmSlatTranslate(&Ept, 0x0000000000100088ULL, LNTVMM_GPA_EXECUTE, &Hpa) == 1);
    HOST_CHECK(Hpa == 0x0000000080000088ULL);
    HOST_CHECK(LntVmmSlatTranslate(&Ept, 0x0000000000100088ULL, LNTVMM_GPA_WRITE, &Hpa) == 0);

    /* 4. VMCB init & IOIO exit sync-out */
    {
        AMD_VMCB Vmcb;
        LNTVMM_VCPU_REGS Regs;
        LNTVMM_EXIT_CONTEXT Exit;
        memset(&Regs, 0, sizeof(Regs));
        Regs.Rip = 0x100000ULL; Regs.Rsp = 0x90000ULL; Regs.Rax = 'H'; Regs.CsSelector = 0x08;
        LntVmmVmcbInit(&Vmcb, &Regs, 0x10000000ULL);
        HOST_CHECK(Vmcb.NpEnable == 1 && Vmcb.NCr3 == 0x10000000ULL && Vmcb.GuestAsid == 1);
        Vmcb.ExitCode = SVM_EXIT_IOIO;
        Vmcb.ExitInfo1 = (0x3F8ULL << 16) | (1U << 4); /* OUT byte to COM1 0x3F8 */
        Vmcb.NextRip = 0x100002ULL;
        LntVmmVmcbSyncOut(&Vmcb, &Regs, &Exit);
        HOST_CHECK(Exit.ExitReason == LNTVMM_EXIT_IO_PORT);
        HOST_CHECK(Exit.u.IoPort.PortNumber == 0x3F8 && Exit.u.IoPort.IsWrite == 1 && Exit.InstructionLength == 2);
    }

    return HOST_CHECK_DONE();
}
