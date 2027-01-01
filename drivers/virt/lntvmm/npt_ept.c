/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     4-level hardware AMD-V NPT & Intel VT-x EPT page tables and VMCB state sync
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "npt_ept.h"

static uint64_t PoolIndexToPa(const LNTVMM_SLAT_CTX *Slat, uint32_t Index)
{
    return Slat->PoolPhysicalBase + ((uint64_t)Index * LNTVMM_PAGE_SIZE);
}

static LNTVMM_PT_PAGE *PaToPoolPage(const LNTVMM_SLAT_CTX *Slat, uint64_t Pa)
{
    uint64_t Delta;
    uint32_t Idx;
    if (Pa < Slat->PoolPhysicalBase)
        return NULL;
    Delta = Pa - Slat->PoolPhysicalBase;
    if ((Delta & (LNTVMM_PAGE_SIZE - 1)) != 0)
        return NULL;
    Idx = (uint32_t)(Delta / LNTVMM_PAGE_SIZE);
    if (Idx >= Slat->UsedPages || Idx >= LNTVMM_PT_POOL_PAGES)
        return NULL;
    return &Slat->Pages[Idx];
}

static int AllocTablePage(LNTVMM_SLAT_CTX *Slat, uint64_t *PaOut, LNTVMM_PT_PAGE **PageOut)
{
    uint32_t Idx;
    if (Slat->UsedPages >= LNTVMM_PT_POOL_PAGES)
        return 0;
    Idx = Slat->UsedPages++;
    memset(&Slat->Pages[Idx], 0, sizeof(LNTVMM_PT_PAGE));
    *PaOut = PoolIndexToPa(Slat, Idx);
    *PageOut = &Slat->Pages[Idx];
    return 1;
}

int LntVmmSlatInit(LNTVMM_SLAT_CTX *Slat, LNTVMM_PT_PAGE *PagePool, uint64_t PoolPhysBase, uint32_t IsEpt)
{
    if (!Slat || !PagePool || (PoolPhysBase & (LNTVMM_PAGE_SIZE - 1)) != 0)
        return 0;
    memset(Slat, 0, sizeof(*Slat));
    Slat->IsEpt = IsEpt ? 1U : 0U;
    Slat->Pages = PagePool;
    Slat->PoolPhysicalBase = PoolPhysBase;
    Slat->UsedPages = 1; /* Page 0 = PML4 root */
    memset(&PagePool[0], 0, sizeof(LNTVMM_PT_PAGE));
    return 1;
}

static uint64_t NonLeafFlags(uint32_t IsEpt)
{
    return IsEpt ? (EPT_R | EPT_W | EPT_X) : (NPT_P | NPT_RW | NPT_US);
}

static uint64_t LeafFlags(uint32_t IsEpt, uint32_t Flags)
{
    if (IsEpt)
    {
        uint64_t bits = EPT_MEM_WB;
        if (Flags & LNTVMM_GPA_READ)    bits |= EPT_R;
        if (Flags & LNTVMM_GPA_WRITE)   bits |= EPT_W;
        if (Flags & LNTVMM_GPA_EXECUTE) bits |= EPT_X;
        return bits;
    }
    else
    {
        uint64_t bits = NPT_P | NPT_US;
        if (Flags & LNTVMM_GPA_WRITE)     bits |= NPT_RW;
        if (!(Flags & LNTVMM_GPA_EXECUTE)) bits |= NPT_NX;
        return bits;
    }
}

int LntVmmSlatMapPage(LNTVMM_SLAT_CTX *Slat, uint64_t Gpa, uint64_t Hpa, uint32_t Flags)
{
    LNTVMM_PT_PAGE *Table;
    uint32_t Level;
    uint64_t Mask;

    if (!Slat || !Slat->Pages || Slat->UsedPages == 0)
        return 0;
    if ((Gpa & (LNTVMM_PAGE_SIZE - 1)) != 0 || (Hpa & (LNTVMM_PAGE_SIZE - 1)) != 0)
        return 0;
    if ((Gpa >> 48) != 0)
        return 0;

    Mask = Slat->IsEpt ? EPT_ADDR_MASK : NPT_ADDR_MASK;
    Table = &Slat->Pages[0];
    for (Level = 3; Level > 0; --Level)
    {
        uint32_t Shift = 12U + Level * 9U;
        uint32_t Idx = (uint32_t)((Gpa >> Shift) & 0x1FFU);
        uint64_t Entry = Table->Entries[Idx];
        LNTVMM_PT_PAGE *Next = NULL;

        if (Entry == 0)
        {
            uint64_t ChildPa = 0;
            if (!AllocTablePage(Slat, &ChildPa, &Next))
                return 0;
            Table->Entries[Idx] = (ChildPa & Mask) | NonLeafFlags(Slat->IsEpt);
        }
        else
        {
            Next = PaToPoolPage(Slat, Entry & Mask);
            if (!Next)
                return 0;
        }
        Table = Next;
    }

    Table->Entries[(uint32_t)((Gpa >> 12) & 0x1FFU)] = (Hpa & Mask) | LeafFlags(Slat->IsEpt, Flags);
    return 1;
}

int LntVmmSlatUnmapPage(LNTVMM_SLAT_CTX *Slat, uint64_t Gpa)
{
    LNTVMM_PT_PAGE *Table;
    uint32_t Level;
    uint64_t Mask;

    if (!Slat || !Slat->Pages || Slat->UsedPages == 0 || (Gpa & (LNTVMM_PAGE_SIZE - 1)) != 0)
        return 0;
    Mask = Slat->IsEpt ? EPT_ADDR_MASK : NPT_ADDR_MASK;
    Table = &Slat->Pages[0];
    for (Level = 3; Level > 0; --Level)
    {
        uint32_t Idx = (uint32_t)((Gpa >> (12U + Level * 9U)) & 0x1FFU);
        uint64_t Entry = Table->Entries[Idx];
        if (Entry == 0)
            return 0;
        Table = PaToPoolPage(Slat, Entry & Mask);
        if (!Table)
            return 0;
    }
    {
        uint32_t PtIdx = (uint32_t)((Gpa >> 12) & 0x1FFU);
        if (Table->Entries[PtIdx] == 0)
            return 0;
        Table->Entries[PtIdx] = 0;
        return 1;
    }
}

int LntVmmSlatTranslate(const LNTVMM_SLAT_CTX *Slat, uint64_t Gpa, uint32_t RequiredFlags, uint64_t *HpaOut)
{
    const LNTVMM_PT_PAGE *Table;
    uint32_t Level;
    uint64_t Mask, Leaf;

    if (!Slat || !Slat->Pages || Slat->UsedPages == 0 || !HpaOut || (Gpa >> 48) != 0)
        return 0;
    Mask = Slat->IsEpt ? EPT_ADDR_MASK : NPT_ADDR_MASK;
    Table = &Slat->Pages[0];
    for (Level = 3; Level > 0; --Level)
    {
        uint32_t Idx = (uint32_t)((Gpa >> (12U + Level * 9U)) & 0x1FFU);
        uint64_t Entry = Table->Entries[Idx];
        if (Entry == 0)
            return 0;
        Table = PaToPoolPage(Slat, Entry & Mask);
        if (!Table)
            return 0;
    }
    Leaf = Table->Entries[(uint32_t)((Gpa >> 12) & 0x1FFU)];
    if (Leaf == 0)
        return 0;
    if (Slat->IsEpt)
    {
        if ((RequiredFlags & LNTVMM_GPA_READ) && !(Leaf & EPT_R)) return 0;
        if ((RequiredFlags & LNTVMM_GPA_WRITE) && !(Leaf & EPT_W)) return 0;
        if ((RequiredFlags & LNTVMM_GPA_EXECUTE) && !(Leaf & EPT_X)) return 0;
    }
    else
    {
        if (!(Leaf & NPT_P)) return 0;
        if ((RequiredFlags & LNTVMM_GPA_WRITE) && !(Leaf & NPT_RW)) return 0;
        if ((RequiredFlags & LNTVMM_GPA_EXECUTE) && (Leaf & NPT_NX)) return 0;
    }
    *HpaOut = (Leaf & Mask) | (Gpa & (LNTVMM_PAGE_SIZE - 1));
    return 1;
}

uint64_t LntVmmSlatBuildEptp(const LNTVMM_SLAT_CTX *Slat)
{
    if (!Slat || !Slat->IsEpt)
        return 0;
    /* WB memory type (6) | 4-level page-walk length minus 1 (3 << 3) | PML4 PA */
    return (Slat->PoolPhysicalBase & EPT_ADDR_MASK) | (3ULL << 3) | 6ULL;
}

void LntVmmVmcbInit(AMD_VMCB *Vmcb, const LNTVMM_VCPU_REGS *Regs, uint64_t NptRootPa)
{
    memset(Vmcb, 0, sizeof(*Vmcb));
    Vmcb->InterceptMisc1 = SVM_INTERCEPT_CPUID | SVM_INTERCEPT_HLT |
                           SVM_INTERCEPT_IOIO | SVM_INTERCEPT_MSR | SVM_INTERCEPT_SHUTDOWN;
    Vmcb->InterceptMisc2 = SVM_INTERCEPT2_VMRUN;
    Vmcb->GuestAsid = 1;
    if (NptRootPa != 0)
    {
        Vmcb->NpEnable = 1;
        Vmcb->NCr3 = NptRootPa;
    }

    if (Regs->Efer & 0x500ULL)
    {
        Vmcb->Cs.Selector = 0x0008;
        Vmcb->Cs.Base     = 0ULL;
        Vmcb->Cs.Limit    = 0xFFFFFFFFU;
        Vmcb->Cs.Attrib   = 0x029B;
    }
    else
    {
        Vmcb->Cs.Selector = Regs->CsSelector;
        Vmcb->Cs.Base     = Regs->CsBase;
        Vmcb->Cs.Limit    = Regs->CsLimit;
        Vmcb->Cs.Attrib   = 0x009B;
    }

    Vmcb->Ds.Selector = Regs->DsSelector; Vmcb->Ds.Base = Regs->DsBase; Vmcb->Ds.Limit = Regs->DsLimit; Vmcb->Ds.Attrib = 0x0093;
    Vmcb->Es.Selector = Regs->EsSelector; Vmcb->Es.Base = Regs->EsBase; Vmcb->Es.Limit = Regs->EsLimit; Vmcb->Es.Attrib = 0x0093;
    Vmcb->Ss.Selector = Regs->SsSelector; Vmcb->Ss.Base = Regs->SsBase; Vmcb->Ss.Limit = Regs->SsLimit; Vmcb->Ss.Attrib = 0x0093;

    Vmcb->Cr0    = Regs->Cr0;
    Vmcb->Cr3    = Regs->Cr3;
    Vmcb->Cr4    = Regs->Cr4;
    Vmcb->Dr6    = 0xFFFF0FF0ULL;
    Vmcb->Dr7    = 0x00000400ULL;
    Vmcb->Efer   = Regs->Efer | (1ULL << 12); /* SVME required inside guest EFER on AMD-V */
    Vmcb->Rflags = Regs->Rflags | 0x2ULL;
    Vmcb->Rip    = Regs->Rip;
    Vmcb->Rsp    = Regs->Rsp;
    Vmcb->Rax    = Regs->Rax;
}

void LntVmmVmcbSyncOut(const AMD_VMCB *Vmcb, LNTVMM_VCPU_REGS *Regs, LNTVMM_EXIT_CONTEXT *ExitOut)
{
    Regs->Rip    = Vmcb->Rip;
    Regs->Rsp    = Vmcb->Rsp;
    Regs->Rax    = Vmcb->Rax;
    Regs->Rflags = Vmcb->Rflags;
    Regs->Cr0    = Vmcb->Cr0;
    Regs->Cr3    = Vmcb->Cr3;
    Regs->Cr4    = Vmcb->Cr4;

    memset(ExitOut, 0, sizeof(*ExitOut));
    ExitOut->ExitReason = LntVmmDecodeSvmExit(Vmcb->ExitCode);
    ExitOut->Rip = Vmcb->Rip;
    ExitOut->Rflags = Vmcb->Rflags;
    if (Vmcb->NextRip > Vmcb->Rip && (Vmcb->NextRip - Vmcb->Rip) <= 15)
        ExitOut->InstructionLength = (uint32_t)(Vmcb->NextRip - Vmcb->Rip);

    if (ExitOut->ExitReason == LNTVMM_EXIT_MEMORY)
    {
        ExitOut->u.Memory.Gpa = Vmcb->ExitInfo2;
        ExitOut->u.Memory.AccessType = (uint32_t)(Vmcb->ExitInfo1 & 0x7U);
    }
    else if (ExitOut->ExitReason == LNTVMM_EXIT_IO_PORT)
    {
        ExitOut->u.IoPort.PortNumber = (uint16_t)((Vmcb->ExitInfo1 >> 16) & 0xFFFFU);
        ExitOut->u.IoPort.IsWrite = (Vmcb->ExitInfo1 & 1U) ? 0U : 1U;
        ExitOut->u.IoPort.AccessSize = (uint8_t)((Vmcb->ExitInfo1 >> 4) & 0x7U);
        ExitOut->u.IoPort.Rax = Vmcb->Rax;
        if (Vmcb->ExitInfo2 > Vmcb->Rip && (Vmcb->ExitInfo2 - Vmcb->Rip) <= 15)
        {
            ExitOut->InstructionLength = (uint32_t)(Vmcb->ExitInfo2 - Vmcb->Rip);
            Regs->Rip = Vmcb->ExitInfo2;
        }
    }
    else if (ExitOut->ExitReason == LNTVMM_EXIT_MSR)
    {
        ExitOut->u.Msr.MsrNumber = (uint32_t)Regs->Rcx;
        ExitOut->u.Msr.IsWrite = (uint32_t)(Vmcb->ExitInfo1 & 1U);
        ExitOut->u.Msr.Rax = Vmcb->Rax;
        ExitOut->u.Msr.Rdx = Regs->Rdx;
    }
}
