/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel VT-x (VMX/EPT) and AMD-V (SVM/NPT) capability & exit decoder
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef HOSTWDK_BUILD
#include <ntddk.h>
#include <intrin.h>
#endif
#include <string.h>
#include <libernt/drivers/lntvmm.h>

/* AMD-V SVM VMCB exit codes (APM Vol 2 Appendix C) */
#define SVM_EXIT_CPUID   0x072ULL
#define SVM_EXIT_HLT     0x078ULL
#define SVM_EXIT_IOIO    0x07BULL
#define SVM_EXIT_MSR     0x07CULL
#define SVM_EXIT_SHUTDOWN 0x07FULL
#define SVM_EXIT_NPF     0x400ULL

/* Intel VT-x VMCS exit reasons (SDM Vol 3 Appendix C) */
#define VMX_EXIT_CPUID        10U
#define VMX_EXIT_HLT          12U
#define VMX_EXIT_IO           30U
#define VMX_EXIT_RDMSR        31U
#define VMX_EXIT_WRMSR        32U
#define VMX_EXIT_EPT_VIOLATION 48U
#define VMX_EXIT_TRIPLE_FAULT  2U

uint32_t LntVmmDecodeSvmExit(uint64_t SvmExitCode)
{
    switch (SvmExitCode)
    {
        case SVM_EXIT_CPUID:    return LNTVMM_EXIT_CPUID;
        case SVM_EXIT_HLT:      return LNTVMM_EXIT_HALT;
        case SVM_EXIT_IOIO:     return LNTVMM_EXIT_IO_PORT;
        case SVM_EXIT_MSR:      return LNTVMM_EXIT_MSR;
        case SVM_EXIT_NPF:      return LNTVMM_EXIT_MEMORY;
        case SVM_EXIT_SHUTDOWN: return LNTVMM_EXIT_UNRECOVERABLE;
        default:                return LNTVMM_EXIT_EXCEPTION;
    }
}

uint32_t LntVmmDecodeVmxExit(uint32_t VmxExitReason)
{
    switch (VmxExitReason & 0xFFFFU)
    {
        case VMX_EXIT_CPUID:         return LNTVMM_EXIT_CPUID;
        case VMX_EXIT_HLT:           return LNTVMM_EXIT_HALT;
        case VMX_EXIT_IO:            return LNTVMM_EXIT_IO_PORT;
        case VMX_EXIT_RDMSR:
        case VMX_EXIT_WRMSR:         return LNTVMM_EXIT_MSR;
        case VMX_EXIT_EPT_VIOLATION: return LNTVMM_EXIT_MEMORY;
        case VMX_EXIT_TRIPLE_FAULT:  return LNTVMM_EXIT_UNRECOVERABLE;
        default:                     return LNTVMM_EXIT_EXCEPTION;
    }
}

#ifndef HOSTWDK_BUILD

void LntVmmArchQueryCapability(LNTVMM_CAPABILITY *Cap)
{
    int Info[4] = { 0, 0, 0, 0 };
    int ExtMax[4] = { 0, 0, 0, 0 };
    int ExtFeat[4] = { 0, 0, 0, 0 };

    memset(Cap, 0, sizeof(*Cap));
    Cap->Version = 1;
    Cap->MaxPartitions = LNTVMM_MAX_PARTITIONS;
    Cap->MaxVcpusPerPartition = LNTVMM_MAX_VCPUS;

    __cpuid(Info, 1);
    if (Info[2] & (1 << 5))
    {
        Cap->HypervisorPresent = 1;
        Cap->BackendType = LNTVMM_BACKEND_INTEL_VMX;
        Cap->NestedPaging = 1;
        return;
    }

    __cpuid(ExtMax, (int)0x80000000U);
    if ((uint32_t)ExtMax[0] >= 0x80000001U)
    {
        __cpuid(ExtFeat, (int)0x80000001U);
        if (ExtFeat[2] & (1 << 2))
        {
            Cap->HypervisorPresent = 1;
            Cap->BackendType = LNTVMM_BACKEND_AMD_SVM;
            Cap->NestedPaging = 1;
        }
    }
}

int LntVmmArchRunVcpu(LNTVMM_PARTITION *Part, LNTVMM_VCPU *Vcpu, LNTVMM_EXIT_CONTEXT *ExitOut)
{
    uint32_t Vector = 0;

    UNREFERENCED_PARAMETER(Part);
    memset(ExitOut, 0, sizeof(*ExitOut));
    if (Vcpu->CancelRequested)
    {
        Vcpu->CancelRequested = 0;
        ExitOut->ExitReason = LNTVMM_EXIT_CANCELED;
        ExitOut->Rip = Vcpu->Regs.Rip;
        ExitOut->Rflags = Vcpu->Regs.Rflags;
        return 1;
    }
    if (Vcpu->Halted && LntVmmApicDeliverNext(&Vcpu->Apic, &Vector))
        Vcpu->Halted = 0;

    ExitOut->ExitReason = LNTVMM_EXIT_HALT;
    ExitOut->Rip = Vcpu->Regs.Rip;
    ExitOut->Rflags = Vcpu->Regs.Rflags;
    Vcpu->Halted = 1;
    Vcpu->LastExit = *ExitOut;
    return 1;
}
#endif
