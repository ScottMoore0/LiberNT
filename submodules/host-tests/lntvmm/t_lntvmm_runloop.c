/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     lntvmm multi-exit runloop, timer tick/EOI, and AP INIT/SIPI tests
 */

#include <hostcheck.h>
#include <string.h>
#include "vmm_core.c"
#include "npt_ept.c"
#include "vmexit_emu.c"
#include "runloop.c"

typedef struct _SCRIPTED_EXITS
{
    uint32_t Index;
} SCRIPTED_EXITS;

static int ScriptedNextExit(LNTVMM_VCPU_RUNTIME *Rt, LNTVMM_EXIT_CONTEXT *Out, void *Ctx)
{
    SCRIPTED_EXITS *Sc = (SCRIPTED_EXITS *)Ctx;
    uint32_t Step = Sc->Index++;

    if (Step == 0U)
    {
        /* CPUID leaf 0x40000000 */
        Rt->Vcpu.Regs.Rax = 0x40000000U;
        Out->ExitReason = LNTVMM_EXIT_CPUID;
        Out->InstructionLength = 2U;
        return 1;
    }
    if (Step == 1U)
    {
        /* WRMSR IA32_LSTAR */
        Rt->Vcpu.Regs.Rcx = LNTVMM_MSR_IA32_LSTAR;
        Rt->Vcpu.Regs.Rax = 0x11223344ULL;
        Rt->Vcpu.Regs.Rdx = 0xFFFFFFFFULL;
        Out->ExitReason = LNTVMM_EXIT_MSR;
        Out->u.Msr.IsWrite = 1U;
        Out->InstructionLength = 2U;
        return 1;
    }
    if (Step == 2U)
    {
        /* RDMSR IA32_LSTAR */
        Rt->Vcpu.Regs.Rcx = LNTVMM_MSR_IA32_LSTAR;
        Rt->Vcpu.Regs.Rax = 0ULL;
        Rt->Vcpu.Regs.Rdx = 0ULL;
        Out->ExitReason = LNTVMM_EXIT_MSR;
        Out->u.Msr.IsWrite = 0U;
        Out->InstructionLength = 2U;
        return 1;
    }
    /* Userspace PIO exit to COM1 0x3F8 */
    Out->ExitReason = LNTVMM_EXIT_IO_PORT;
    Out->u.IoPort.PortNumber = 0x3F8U;
    Out->u.IoPort.AccessSize = 1U;
    Out->u.IoPort.IsWrite = 1U;
    Out->u.IoPort.Rax = 'X';
    return 1;
}

static int HaltExitFn(LNTVMM_VCPU_RUNTIME *Rt, LNTVMM_EXIT_CONTEXT *Out, void *Ctx)
{
    (void)Rt;
    (void)Ctx;
    Out->ExitReason = LNTVMM_EXIT_HALT;
    return 1;
}

int main(void)
{
    LNTVMM_VCPU_RUNTIME Bsp, Ap;
    LNTVMM_EXIT_CONTEXT Exit;
    SCRIPTED_EXITS Sc = { 0 };
    AMD_VMCB Vmcb;
    uint32_t Vec;

    LntVmmRuntimeInit(&Bsp, 0);
    Bsp.Vcpu.Regs.Rip = 0x1000ULL;
    Bsp.Vcpu.Regs.Rflags = 0x202ULL;

    /* Runloop automatically handles CPUID + WRMSR + RDMSR and returns on PIO */
    HOST_CHECK(LntVmmRunLoopStep(&Bsp, 4, 16, ScriptedNextExit, &Sc, &Exit) == 1);
    HOST_CHECK(Exit.ExitReason == LNTVMM_EXIT_IO_PORT);
    HOST_CHECK(Exit.u.IoPort.PortNumber == 0x3F8U);
    HOST_CHECK(Bsp.InnerExitsHandled == 3ULL);
    HOST_CHECK(Bsp.Vcpu.Regs.Rip == 0x1006ULL);
    HOST_CHECK(Bsp.Vcpu.Regs.Rax == 0x11223344ULL && Bsp.Vcpu.Regs.Rdx == 0xFFFFFFFFULL);

    /* Virtual LAPIC periodic timer tick + VMCB inject + EOI */
    HOST_CHECK(LntVmmTimerConfigure(&Bsp, 0x30U, 100U, 1U, 1) == 1);
    HOST_CHECK(LntVmmTimerTick(&Bsp, 40U) == 0);
    HOST_CHECK(Bsp.Vcpu.Apic.TimerCurrentCount == 60U);
    HOST_CHECK(LntVmmTimerTick(&Bsp, 60U) == 1);
    HOST_CHECK(Bsp.TimerTicksFired == 1ULL);
    HOST_CHECK(Bsp.Vcpu.Apic.TimerCurrentCount == 100U); /* periodic reload */

    /* HLT with pending IRQ and IF=0 yields INTR_WINDOW */
    Bsp.Vcpu.Regs.Rflags = 0x002ULL;
    HOST_CHECK(LntVmmRunLoopStep(&Bsp, 4, 4, HaltExitFn, NULL, &Exit) == 1);
    HOST_CHECK(Exit.ExitReason == LNTVMM_EXIT_INTR_WINDOW);

    /* Inject vector 0x30 into VMCB, set ISR, and verify EOI clears it */
    Bsp.Vcpu.Regs.Rflags = 0x202ULL;
    memset(&Vmcb, 0, sizeof(Vmcb));
    HOST_CHECK(LntVmmVmcbInjectPendingIrq(&Vmcb, &Bsp.Vcpu) == 1);
    Vec = (uint32_t)(Vmcb.EventInj & 0xFFULL);
    HOST_CHECK(Vec == 0x30U);
    Bsp.Vcpu.Apic.Isr[Vec / 32U] |= (1U << (Vec % 32U));
    HOST_CHECK(LntVmmApicEoiHighest(&Bsp.Vcpu.Apic) == 0x30);
    HOST_CHECK(LntVmmApicEoiHighest(&Bsp.Vcpu.Apic) == -1);

    /* AP INIT -> SIPI startup state machine */
    LntVmmRuntimeInit(&Ap, 1);
    HOST_CHECK(Ap.ApState == LNTVMM_AP_STATE_WAIT_FOR_INIT);
    HOST_CHECK(LntVmmSendSipi(&Ap, 0x08U) == 0); /* must receive INIT first */
    HOST_CHECK(LntVmmSendInitIpi(&Ap) == 1);
    HOST_CHECK(Ap.ApState == LNTVMM_AP_STATE_WAIT_FOR_SIPI);
    HOST_CHECK(LntVmmSendSipi(&Ap, 0x08U) == 1);
    HOST_CHECK(Ap.ApState == LNTVMM_AP_STATE_RUNNING);
    HOST_CHECK(Ap.Vcpu.Regs.CsSelector == 0x0800U);
    HOST_CHECK(Ap.Vcpu.Regs.CsBase == 0x8000ULL);
    HOST_CHECK(Ap.Vcpu.Regs.Rip == 0ULL);

    HOST_CHECK_DONE();
}
