/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VMEXIT CPUID, MSR, IOIO, and LAPIC interrupt injection engine
 */

#include <string.h>
#include "vmexit_emu.h"

void LntVmmMsrStateInit(LNTVMM_MSR_STATE *State, uint32_t VpIndex)
{
    if (!State)
        return;
    memset(State, 0, sizeof(*State));
    /* Default xAPIC base 0xFEE00000, enabled (bit 11), BSP bit (bit 8) on VP 0 */
    State->ApicBase = 0xFEE00800ULL | ((VpIndex == 0U) ? 0x100ULL : 0ULL);
    State->Pat = 0x0007040600070406ULL;
}

void LntVmmEmulateCpuid(uint32_t Leaf, uint32_t Subleaf, uint32_t VpIndex, uint32_t MaxVcpus,
                        uint32_t *Eax, uint32_t *Ebx, uint32_t *Ecx, uint32_t *Edx)
{
    uint32_t a = 0, b = 0, c = 0, d = 0;

    (void)Subleaf;
    if (MaxVcpus == 0U)
        MaxVcpus = 1U;

    switch (Leaf)
    {
        case 0x00000000U:
            a = 0x0000000DU;
            /* "AuthenticAMD" / generic x86-64 vendor string */
            b = 0x68747541U; /* "Auth" */
            d = 0x69746E65U; /* "enti" */
            c = 0x444D4163U; /* "cAMD" */
            break;
        case 0x00000001U:
            a = 0x00080F10U;
            b = ((VpIndex & 0xFFU) << 24) | ((MaxVcpus & 0xFFU) << 16) | (8U << 8);
            /* SSE3, SSSE3, SSE4.1, SSE4.2, POPCNT, X2APIC, HYPERVISOR (bit 31) */
            c = (1U << 0) | (1U << 9) | (1U << 19) | (1U << 20) | (1U << 21) | (1U << 23) | (1U << 31);
            /* FPU, TSC, MSR, PAE, CX8, APIC, SEP, MTRR, PGE, CMOV, PAT, FXSR, SSE, SSE2 */
            d = (1U << 0) | (1U << 4) | (1U << 5) | (1U << 6) | (1U << 8) | (1U << 9) |
                (1U << 11) | (1U << 12) | (1U << 13) | (1U << 15) | (1U << 16) |
                (1U << 24) | (1U << 25) | (1U << 26);
            break;
        case 0x40000000U:
            /* Hypervisor signature: "LiberNTVMM\0\0" */
            a = 0x40000001U;
            b = 0x6562694CU; /* "Libe" */
            c = 0x544E72U | ((uint32_t)'V' << 24); /* "rNTV" */
            d = 0x00004D4DU; /* "MM\0\0" */
            break;
        case 0x40000001U:
            a = 0x3130564CU; /* "LV01" */
            break;
        case 0x80000000U:
            a = 0x80000008U;
            break;
        case 0x80000001U:
            /* SYSCALL/SYSRET (11), NX (20), 1GB pages (26), RDTSCP (27), LM (29) */
            d = (1U << 11) | (1U << 20) | (1U << 26) | (1U << 27) | (1U << 29);
            break;
        case 0x80000008U:
            /* 48-bit physical, 48-bit virtual address width */
            a = (48U << 8) | 48U;
            break;
        default:
            break;
    }

    if (Eax) *Eax = a;
    if (Ebx) *Ebx = b;
    if (Ecx) *Ecx = c;
    if (Edx) *Edx = d;
}

int LntVmmEmulateMsrRead(const LNTVMM_VCPU *Vcpu, const LNTVMM_MSR_STATE *Msr, uint32_t Index, uint64_t *ValueOut)
{
    if (!Vcpu || !Msr || !ValueOut)
        return 0;

    switch (Index)
    {
        case LNTVMM_MSR_IA32_APIC_BASE:      *ValueOut = Msr->ApicBase; return 1;
        case LNTVMM_MSR_IA32_PAT:            *ValueOut = Msr->Pat; return 1;
        case LNTVMM_MSR_IA32_EFER:           *ValueOut = Vcpu->Regs.Efer; return 1;
        case LNTVMM_MSR_IA32_STAR:           *ValueOut = Msr->Star; return 1;
        case LNTVMM_MSR_IA32_LSTAR:          *ValueOut = Msr->Lstar; return 1;
        case LNTVMM_MSR_IA32_CSTAR:          *ValueOut = Msr->Cstar; return 1;
        case LNTVMM_MSR_IA32_SFMASK:         *ValueOut = Msr->Sfmask; return 1;
        case LNTVMM_MSR_IA32_FS_BASE:        *ValueOut = Vcpu->Regs.FsBase; return 1;
        case LNTVMM_MSR_IA32_GS_BASE:        *ValueOut = Vcpu->Regs.GsBase; return 1;
        case LNTVMM_MSR_IA32_KERNEL_GS_BASE: *ValueOut = Msr->KernelGsBase; return 1;
        case LNTVMM_MSR_IA32_TSC_AUX:        *ValueOut = Msr->TscAux; return 1;
        default:                             *ValueOut = 0; return 0;
    }
}

int LntVmmEmulateMsrWrite(LNTVMM_VCPU *Vcpu, LNTVMM_MSR_STATE *Msr, uint32_t Index, uint64_t Value)
{
    if (!Vcpu || !Msr)
        return 0;

    switch (Index)
    {
        case LNTVMM_MSR_IA32_APIC_BASE:      Msr->ApicBase = Value; return 1;
        case LNTVMM_MSR_IA32_PAT:            Msr->Pat = Value; return 1;
        case LNTVMM_MSR_IA32_EFER:           Vcpu->Regs.Efer = Value; return 1;
        case LNTVMM_MSR_IA32_STAR:           Msr->Star = Value; return 1;
        case LNTVMM_MSR_IA32_LSTAR:          Msr->Lstar = Value; return 1;
        case LNTVMM_MSR_IA32_CSTAR:          Msr->Cstar = Value; return 1;
        case LNTVMM_MSR_IA32_SFMASK:         Msr->Sfmask = Value; return 1;
        case LNTVMM_MSR_IA32_FS_BASE:        Vcpu->Regs.FsBase = Value; return 1;
        case LNTVMM_MSR_IA32_GS_BASE:        Vcpu->Regs.GsBase = Value; return 1;
        case LNTVMM_MSR_IA32_KERNEL_GS_BASE: Msr->KernelGsBase = Value; return 1;
        case LNTVMM_MSR_IA32_TSC_AUX:        Msr->TscAux = Value; return 1;
        default:                             return 0;
    }
}

int LntVmmDecodeSvmIoInfo(uint64_t ExitInfo1, uint16_t *PortOut, uint8_t *SizeOut, uint8_t *IsWriteOut)
{
    uint8_t Size = 0;

    if (ExitInfo1 & SVM_IOIO_SZ8_MASK)
        Size = 1;
    else if (ExitInfo1 & SVM_IOIO_SZ16_MASK)
        Size = 2;
    else if (ExitInfo1 & SVM_IOIO_SZ32_MASK)
        Size = 4;
    else
        return 0;

    if (PortOut)
        *PortOut = (uint16_t)((ExitInfo1 >> SVM_IOIO_PORT_SHIFT) & 0xFFFFU);
    if (SizeOut)
        *SizeOut = Size;
    if (IsWriteOut)
        *IsWriteOut = (ExitInfo1 & SVM_IOIO_TYPE_IN) ? 0U : 1U;
    return 1;
}

int LntVmmVmcbInjectPendingIrq(AMD_VMCB *Vmcb, LNTVMM_VCPU *Vcpu)
{
    uint32_t Vector = 0;

    if (!Vmcb || !Vcpu)
        return 0;
    /* Only inject external interrupts when guest IF=1 (RFLAGS bit 9) */
    if ((Vcpu->Regs.Rflags & (1ULL << 9)) == 0)
        return 0;
    if (!LntVmmApicDeliverNext(&Vcpu->Apic, &Vector))
        return 0;

    Vmcb->EventInj = SVM_EVENTINJ_VALID | SVM_EVENTINJ_TYPE_INTR | (uint64_t)(Vector & 0xFFU);
    Vcpu->Halted = 0;
    return 1;
}

int LntVmmHandleExit(LNTVMM_VCPU *Vcpu, LNTVMM_MSR_STATE *Msr, uint32_t MaxVcpus,
                     LNTVMM_EXIT_CONTEXT *ExitCtx)
{
    if (!Vcpu || !Msr || !ExitCtx)
        return 0;

    switch (ExitCtx->ExitReason)
    {
        case LNTVMM_EXIT_CPUID:
        {
            uint32_t a, b, c, d;
            LntVmmEmulateCpuid((uint32_t)Vcpu->Regs.Rax, (uint32_t)Vcpu->Regs.Rcx,
                               Vcpu->VpIndex, MaxVcpus, &a, &b, &c, &d);
            Vcpu->Regs.Rax = a;
            Vcpu->Regs.Rbx = b;
            Vcpu->Regs.Rcx = c;
            Vcpu->Regs.Rdx = d;
            Vcpu->Regs.Rip += (ExitCtx->InstructionLength ? ExitCtx->InstructionLength : 2U);
            ExitCtx->u.Cpuid.Rax = a;
            ExitCtx->u.Cpuid.Rbx = b;
            ExitCtx->u.Cpuid.Rcx = c;
            ExitCtx->u.Cpuid.Rdx = d;
            return 1; /* handled in-kernel */
        }
        case LNTVMM_EXIT_MSR:
        {
            uint32_t Index = (uint32_t)Vcpu->Regs.Rcx;
            if (ExitCtx->u.Msr.IsWrite)
            {
                uint64_t Val = ((uint64_t)(uint32_t)Vcpu->Regs.Rdx << 32) | (uint32_t)Vcpu->Regs.Rax;
                if (LntVmmEmulateMsrWrite(Vcpu, Msr, Index, Val))
                {
                    Vcpu->Regs.Rip += (ExitCtx->InstructionLength ? ExitCtx->InstructionLength : 2U);
                    return 1;
                }
            }
            else
            {
                uint64_t Val = 0;
                if (LntVmmEmulateMsrRead(Vcpu, Msr, Index, &Val))
                {
                    Vcpu->Regs.Rax = (uint32_t)(Val & 0xFFFFFFFFULL);
                    Vcpu->Regs.Rdx = (uint32_t)(Val >> 32);
                    Vcpu->Regs.Rip += (ExitCtx->InstructionLength ? ExitCtx->InstructionLength : 2U);
                    return 1;
                }
            }
            return 0; /* forward unknown MSR to userspace VMM */
        }
        case LNTVMM_EXIT_HALT:
            Vcpu->Halted = 1;
            Vcpu->Regs.Rip += (ExitCtx->InstructionLength ? ExitCtx->InstructionLength : 1U);
            return 0; /* report halt to VMM */
        default:
            return 0; /* forward I/O, MMIO, unrecoverable exits to userspace VMM */
    }
}
