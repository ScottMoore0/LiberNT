/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Multi-exit vCPU runloop, virtual LAPIC/PIT timer tick, EOI, and AP INIT/SIPI
 */

#include <string.h>
#include "runloop.h"

static int LntVmmHasPendingIrr(const LNTVMM_LAPIC *Apic)
{
    uint32_t i;
    if (!Apic)
        return 0;
    for (i = 0; i < 8U; ++i)
    {
        if (Apic->Irr[i] != 0U)
            return 1;
    }
    return 0;
}

void LntVmmRuntimeInit(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t VpIndex)
{
    if (!Runtime)
        return;
    memset(Runtime, 0, sizeof(*Runtime));
    Runtime->Vcpu.Active = 1U;
    Runtime->Vcpu.VpIndex = VpIndex;
    LntVmmApicInit(&Runtime->Vcpu.Apic, VpIndex);
    LntVmmMsrStateInit(&Runtime->Msr, VpIndex);
    Runtime->ApState = (VpIndex == 0U) ? LNTVMM_AP_STATE_RUNNING : LNTVMM_AP_STATE_WAIT_FOR_INIT;
    Runtime->TimerDivide = 1U;
}

int LntVmmSendInitIpi(LNTVMM_VCPU_RUNTIME *Runtime)
{
    if (!Runtime)
        return 0;
    memset(&Runtime->Vcpu.Regs, 0, sizeof(Runtime->Vcpu.Regs));
    Runtime->Vcpu.Regs.Rflags = 0x2ULL;
    Runtime->Vcpu.Regs.Cr0 = 0x60000010ULL;
    Runtime->Vcpu.Regs.CsSelector = 0xF000U;
    Runtime->Vcpu.Regs.CsBase = 0xFFFF0000ULL;
    Runtime->Vcpu.Regs.CsLimit = 0xFFFFU;
    Runtime->Vcpu.Regs.Rip = 0xFFF0ULL;
    Runtime->Vcpu.Halted = 0U;
    Runtime->ApState = LNTVMM_AP_STATE_WAIT_FOR_SIPI;
    return 1;
}

int LntVmmSendSipi(LNTVMM_VCPU_RUNTIME *Runtime, uint8_t StartupVector)
{
    if (!Runtime || Runtime->ApState != LNTVMM_AP_STATE_WAIT_FOR_SIPI)
        return 0;
    Runtime->Vcpu.Regs.CsSelector = (uint16_t)((uint16_t)StartupVector << 8);
    Runtime->Vcpu.Regs.CsBase = (uint64_t)StartupVector << 12;
    Runtime->Vcpu.Regs.CsLimit = 0xFFFFU;
    Runtime->Vcpu.Regs.Rip = 0ULL;
    Runtime->Vcpu.Regs.Rflags = 0x2ULL;
    Runtime->Vcpu.Halted = 0U;
    Runtime->ApState = LNTVMM_AP_STATE_RUNNING;
    return 1;
}

int LntVmmTimerConfigure(LNTVMM_VCPU_RUNTIME *Runtime, uint8_t Vector,
                         uint32_t InitCount, uint32_t Divide, int Periodic)
{
    uint32_t Lvt;
    if (!Runtime || Vector < 0x20U || Divide == 0U)
        return 0;
    Lvt = (uint32_t)Vector | (Periodic ? LNTVMM_LVT_PERIODIC : 0U);
    Runtime->Vcpu.Apic.TimerLvt = Lvt;
    Runtime->Vcpu.Apic.TimerInitCount = InitCount;
    Runtime->Vcpu.Apic.TimerCurrentCount = InitCount;
    Runtime->TimerDivide = Divide;
    return 1;
}

int LntVmmTimerTick(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t ElapsedTicks)
{
    uint32_t Scaled;
    uint32_t Lvt;
    uint8_t Vec;

    if (!Runtime || ElapsedTicks == 0U)
        return 0;
    if (Runtime->Vcpu.Apic.TimerInitCount == 0U || Runtime->Vcpu.Apic.TimerCurrentCount == 0U)
        return 0;

    Scaled = ElapsedTicks / ((Runtime->TimerDivide != 0U) ? Runtime->TimerDivide : 1U);
    if (Scaled == 0U)
        Scaled = 1U;

    if (Scaled < Runtime->Vcpu.Apic.TimerCurrentCount)
    {
        Runtime->Vcpu.Apic.TimerCurrentCount -= Scaled;
        return 0;
    }

    Lvt = Runtime->Vcpu.Apic.TimerLvt;
    if (Lvt & LNTVMM_LVT_PERIODIC)
        Runtime->Vcpu.Apic.TimerCurrentCount = Runtime->Vcpu.Apic.TimerInitCount;
    else
        Runtime->Vcpu.Apic.TimerCurrentCount = 0U;

    if (Lvt & LNTVMM_LVT_MASKED)
        return 0;

    Vec = (uint8_t)(Lvt & 0xFFU);
    if (Vec < 0x20U)
        return 0;

    Runtime->TimerTicksFired++;
    if (Runtime->Vcpu.Halted)
        Runtime->Vcpu.Halted = 0U;
    return LntVmmApicQueueInterrupt(&Runtime->Vcpu.Apic, Vec);
}

int LntVmmApicEoiHighest(LNTVMM_LAPIC *Apic)
{
    int Word;
    if (!Apic)
        return -1;
    for (Word = 7; Word >= 0; --Word)
    {
        uint32_t Bits = Apic->Isr[Word];
        if (Bits != 0U)
        {
            int Bit;
            for (Bit = 31; Bit >= 0; --Bit)
            {
                if (Bits & (1U << (uint32_t)Bit))
                {
                    Apic->Isr[Word] &= ~(1U << (uint32_t)Bit);
                    return (Word * 32) + Bit;
                }
            }
        }
    }
    return -1;
}

int LntVmmRunLoopStep(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t MaxVcpus,
                      uint32_t MaxInnerExits, LNTVMM_NEXT_EXIT_FN NextExitFn,
                      void *Context, LNTVMM_EXIT_CONTEXT *OutExit)
{
    uint32_t Iter;
    LNTVMM_EXIT_CONTEXT Cur;

    if (!Runtime || !NextExitFn || !OutExit)
        return 0;
    if (MaxInnerExits == 0U)
        MaxInnerExits = 1U;

    if (Runtime->ApState != LNTVMM_AP_STATE_RUNNING)
    {
        memset(OutExit, 0, sizeof(*OutExit));
        OutExit->ExitReason = LNTVMM_EXIT_HALT;
        Runtime->Vcpu.LastExit = *OutExit;
        return 1;
    }

    for (Iter = 0; Iter < MaxInnerExits; ++Iter)
    {
        int Handled;
        if (Runtime->Vcpu.CancelRequested)
        {
            memset(OutExit, 0, sizeof(*OutExit));
            OutExit->ExitReason = LNTVMM_EXIT_CANCELED;
            Runtime->Vcpu.LastExit = *OutExit;
            return 1;
        }

        memset(&Cur, 0, sizeof(Cur));
        if (!NextExitFn(Runtime, &Cur, Context))
            return 0;

        if (Cur.ExitReason == LNTVMM_EXIT_CPUID || Cur.ExitReason == LNTVMM_EXIT_MSR)
        {
            Handled = LntVmmHandleExit(&Runtime->Vcpu, &Runtime->Msr, MaxVcpus, &Cur);
            if (Handled)
            {
                Runtime->InnerExitsHandled++;
                continue;
            }
        }

        if (Cur.ExitReason == LNTVMM_EXIT_HALT)
        {
            if (LntVmmHasPendingIrr(&Runtime->Vcpu.Apic))
            {
                Runtime->Vcpu.Halted = 0U;
                if ((Runtime->Vcpu.Regs.Rflags & 0x200ULL) == 0ULL)
                {
                    Cur.ExitReason = LNTVMM_EXIT_INTR_WINDOW;
                    *OutExit = Cur;
                    Runtime->Vcpu.LastExit = Cur;
                    return 1;
                }
                Runtime->InnerExitsHandled++;
                continue;
            }
            Runtime->Vcpu.Halted = 1U;
        }

        *OutExit = Cur;
        Runtime->Vcpu.LastExit = Cur;
        return 1;
    }

    memset(OutExit, 0, sizeof(*OutExit));
    OutExit->ExitReason = LNTVMM_EXIT_CANCELED;
    Runtime->Vcpu.LastExit = *OutExit;
    return 1;
}
