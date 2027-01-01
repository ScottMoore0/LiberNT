/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     lntvmm VMEXIT CPUID, MSR, IOIO, and LAPIC EVENTINJ unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "vmm_core.c"
#include "npt_ept.c"
#include "vmexit_emu.c"

int main(void)
{
    LNTVMM_VCPU Vcpu;
    LNTVMM_MSR_STATE Msr;
    LNTVMM_EXIT_CONTEXT Exit;
    AMD_VMCB Vmcb;
    uint32_t a, b, c, d;
    uint16_t Port = 0;
    uint8_t Size = 0, IsWrite = 0;
    uint64_t Val = 0;

    memset(&Vcpu, 0, sizeof(Vcpu));
    LntVmmApicInit(&Vcpu.Apic, 0);
    LntVmmMsrStateInit(&Msr, 0);

    /* Hypervisor CPUID leaf */
    LntVmmEmulateCpuid(0x40000000U, 0, 0, 4, &a, &b, &c, &d);
    HOST_CHECK(a == 0x40000001U);
    HOST_CHECK(b == 0x6562694CU); /* "Libe" */

    /* CPUID VMEXIT handled in-kernel and advances RIP */
    Vcpu.Regs.Rip = 0x100000ULL;
    Vcpu.Regs.Rax = 0x00000001U;
    memset(&Exit, 0, sizeof(Exit));
    Exit.ExitReason = LNTVMM_EXIT_CPUID;
    Exit.InstructionLength = 2;
    HOST_CHECK(LntVmmHandleExit(&Vcpu, &Msr, 4, &Exit) == 1);
    HOST_CHECK(Vcpu.Regs.Rip == 0x100002ULL);
    HOST_CHECK((Vcpu.Regs.Rcx & (1ULL << 31)) != 0); /* hypervisor present bit */

    /* MSR write + read round-trip (IA32_LSTAR) */
    Vcpu.Regs.Rcx = LNTVMM_MSR_IA32_LSTAR;
    Vcpu.Regs.Rax = 0x89ABCDEFULL;
    Vcpu.Regs.Rdx = 0xFFFFFFFFULL;
    memset(&Exit, 0, sizeof(Exit));
    Exit.ExitReason = LNTVMM_EXIT_MSR;
    Exit.u.Msr.IsWrite = 1;
    HOST_CHECK(LntVmmHandleExit(&Vcpu, &Msr, 4, &Exit) == 1);
    HOST_CHECK(LntVmmEmulateMsrRead(&Vcpu, &Msr, LNTVMM_MSR_IA32_LSTAR, &Val) == 1);
    HOST_CHECK(Val == 0xFFFFFFFF89ABCDEFULL);

    /* AMD SVM IOIO EXITINFO1 decode for OUTB to COM1 0x3F8 */
    HOST_CHECK(LntVmmDecodeSvmIoInfo(((uint64_t)0x3F8U << 16) | SVM_IOIO_SZ8_MASK, &Port, &Size, &IsWrite) == 1);
    HOST_CHECK(Port == 0x3F8U && Size == 1U && IsWrite == 1U);
    HOST_CHECK(LntVmmDecodeSvmIoInfo(((uint64_t)0x3FDU << 16) | SVM_IOIO_SZ8_MASK | SVM_IOIO_TYPE_IN, &Port, &Size, &IsWrite) == 1);
    HOST_CHECK(Port == 0x3FDU && Size == 1U && IsWrite == 0U);

    /* LAPIC EVENTINJ requires IF=1 and injects highest-priority queued vector */
    memset(&Vmcb, 0, sizeof(Vmcb));
    HOST_CHECK(LntVmmApicQueueInterrupt(&Vcpu.Apic, 0x34U) == 1);
    Vcpu.Regs.Rflags = 0x002ULL; /* IF=0 */
    HOST_CHECK(LntVmmVmcbInjectPendingIrq(&Vmcb, &Vcpu) == 0);
    Vcpu.Regs.Rflags = 0x202ULL; /* IF=1 */
    HOST_CHECK(LntVmmVmcbInjectPendingIrq(&Vmcb, &Vcpu) == 1);
    HOST_CHECK(Vmcb.EventInj == (SVM_EVENTINJ_VALID | SVM_EVENTINJ_TYPE_INTR | 0x34ULL));

    HOST_CHECK_DONE();
}
