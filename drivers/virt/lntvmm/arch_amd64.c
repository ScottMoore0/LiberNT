/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Intel VT-x (VMX/EPT) and AMD-V (SVM/VMCB/NPT) hardware backend
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef HOSTWDK_BUILD
#include <ntddk.h>
#include <intrin.h>
#endif
#include <string.h>
#include <libernt/drivers/lntvmm.h>
#include "npt_ept.h"
#include "vmexit_emu.h"

#define SVM_EXIT_CPUID    0x072ULL
#define SVM_EXIT_HLT      0x078ULL
#define SVM_EXIT_IOIO     0x07BULL
#define SVM_EXIT_MSR      0x07CULL
#define SVM_EXIT_SHUTDOWN 0x07FULL
#define SVM_EXIT_NPF      0x400ULL

#define VMX_EXIT_TRIPLE_FAULT  2U
#define VMX_EXIT_CPUID        10U
#define VMX_EXIT_HLT          12U
#define VMX_EXIT_IO           30U
#define VMX_EXIT_RDMSR        31U
#define VMX_EXIT_WRMSR        32U
#define VMX_EXIT_EPT_VIOLATION 48U

#define MSR_EFER          0xC0000080U
#define EFER_SVME         (1ULL << 12)
#define MSR_VM_CR         0xC0010114U
#define VM_CR_SVMDIS      (1ULL << 4)
#define MSR_VM_HSAVE_PA   0xC0010117U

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

static PVOID LntSvmHostSaveVa = NULL;
static PHYSICAL_ADDRESS LntSvmHostSavePa;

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
            uint64_t VmCr = __readmsr(MSR_VM_CR);
            if (!(VmCr & VM_CR_SVMDIS))
            {
                Cap->HypervisorPresent = 1;
                Cap->BackendType = LNTVMM_BACKEND_AMD_SVM;
                Cap->NestedPaging = 1;
            }
        }
    }
}

static BOOLEAN LntSvmEnsureEnabled(void)
{
    PHYSICAL_ADDRESS MaxPa;
    uint64_t Efer;

    if (!LntSvmHostSaveVa)
    {
        MaxPa.QuadPart = -1LL;
        LntSvmHostSaveVa = MmAllocateContiguousMemory(LNTVMM_PAGE_SIZE, MaxPa);
        if (!LntSvmHostSaveVa)
            return FALSE;
        RtlZeroMemory(LntSvmHostSaveVa, LNTVMM_PAGE_SIZE);
        LntSvmHostSavePa = MmGetPhysicalAddress(LntSvmHostSaveVa);
    }

    Efer = __readmsr(MSR_EFER);
    if (!(Efer & EFER_SVME))
        __writemsr(MSR_EFER, Efer | EFER_SVME);
    __writemsr(MSR_VM_HSAVE_PA, (uint64_t)LntSvmHostSavePa.QuadPart);
    return TRUE;
}

int LntVmmArchRunVcpu(LNTVMM_PARTITION *Part, LNTVMM_VCPU *Vcpu, LNTVMM_EXIT_CONTEXT *ExitOut)
{
    LNTVMM_CAPABILITY Cap;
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

    LntVmmArchQueryCapability(&Cap);
    if (Cap.HypervisorPresent && Cap.BackendType == LNTVMM_BACKEND_AMD_SVM && LntSvmEnsureEnabled())
    {
        PHYSICAL_ADDRESS MaxPa;
        AMD_VMCB *Vmcb;

        MaxPa.QuadPart = -1LL;
        Vmcb = (AMD_VMCB *)MmAllocateContiguousMemory(sizeof(AMD_VMCB), MaxPa);
        if (Vmcb)
        {
            PHYSICAL_ADDRESS VmcbPa = MmGetPhysicalAddress(Vmcb);
            LNTVMM_MSR_STATE MsrState;
            LntVmmMsrStateInit(&MsrState, Vcpu->VpIndex);
            LntVmmVmcbInit(Vmcb, &Vcpu->Regs, 0);
            (void)LntVmmVmcbInjectPendingIrq(Vmcb, Vcpu);
            LntSvmRunGuest((uint64_t)VmcbPa.QuadPart, &Vcpu->Regs);
            LntVmmVmcbSyncOut(Vmcb, &Vcpu->Regs, ExitOut);
            if (ExitOut->ExitReason == LNTVMM_EXIT_IO_PORT)
            {
                (void)LntVmmDecodeSvmIoInfo(Vmcb->ExitInfo1,
                                            &ExitOut->u.IoPort.PortNumber,
                                            &ExitOut->u.IoPort.AccessSize,
                                            &ExitOut->u.IoPort.IsWrite);
                ExitOut->u.IoPort.Rax = Vcpu->Regs.Rax;
            }
            (void)LntVmmHandleExit(Vcpu, &MsrState, LNTVMM_MAX_VCPUS, ExitOut);
            MmFreeContiguousMemory(Vmcb);
            Vcpu->LastExit = *ExitOut;
            return 1;
        }
    }

    ExitOut->ExitReason = LNTVMM_EXIT_HALT;
    ExitOut->Rip = Vcpu->Regs.Rip;
    ExitOut->Rflags = Vcpu->Regs.Rflags;
    Vcpu->Halted = 1;
    Vcpu->LastExit = *ExitOut;
    return 1;
}
#endif
