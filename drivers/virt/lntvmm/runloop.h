/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Multi-exit vCPU runloop, virtual LAPIC/PIT timer tick, EOI, and AP INIT/SIPI
 */

#ifndef _LNTVMM_RUNLOOP_H_
#define _LNTVMM_RUNLOOP_H_

#include <stdint.h>
#include <stddef.h>
#include "vmexit_emu.h"

#define LNTVMM_EXIT_INTR_WINDOW         0x0009U

#define LNTVMM_AP_STATE_RUNNING         0U
#define LNTVMM_AP_STATE_WAIT_FOR_INIT   1U
#define LNTVMM_AP_STATE_WAIT_FOR_SIPI   2U

#define LNTVMM_LVT_MASKED               (1U << 16)
#define LNTVMM_LVT_PERIODIC             (1U << 17)

typedef struct _LNTVMM_VCPU_RUNTIME
{
    LNTVMM_VCPU Vcpu;
    LNTVMM_MSR_STATE Msr;
    uint32_t ApState;
    uint32_t TimerDivide;
    uint64_t InnerExitsHandled;
    uint64_t TimerTicksFired;
} LNTVMM_VCPU_RUNTIME;

typedef int (*LNTVMM_NEXT_EXIT_FN)(LNTVMM_VCPU_RUNTIME *Runtime,
                                   LNTVMM_EXIT_CONTEXT *ExitOut,
                                   void *Context);

void LntVmmRuntimeInit(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t VpIndex);
int LntVmmSendInitIpi(LNTVMM_VCPU_RUNTIME *Runtime);
int LntVmmSendSipi(LNTVMM_VCPU_RUNTIME *Runtime, uint8_t StartupVector);
int LntVmmTimerConfigure(LNTVMM_VCPU_RUNTIME *Runtime, uint8_t Vector,
                         uint32_t InitCount, uint32_t Divide, int Periodic);
int LntVmmTimerTick(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t ElapsedTicks);
int LntVmmApicEoiHighest(LNTVMM_LAPIC *Apic);
int LntVmmRunLoopStep(LNTVMM_VCPU_RUNTIME *Runtime, uint32_t MaxVcpus,
                      uint32_t MaxInnerExits, LNTVMM_NEXT_EXIT_FN NextExitFn,
                      void *Context, LNTVMM_EXIT_CONTEXT *OutExit);

#endif /* _LNTVMM_RUNLOOP_H_ */
