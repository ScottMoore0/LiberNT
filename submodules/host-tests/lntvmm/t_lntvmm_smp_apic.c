/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify multi-vCPU SMP APIC INIT/SIPI bring-up and broadcast/unicast IPI delivery
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "drivers/virt/lntvmm/vmm_core.c"
#include "drivers/virt/lntvmm/vmexit_emu.c"
#include "drivers/virt/lntvmm/runloop.c"
#include "drivers/virt/lntvmm/smp_apic.c"

static uint32_t MakeIcr(uint8_t Vec, uint32_t DelivMode, uint32_t Shorthand, int AssertLevel)
{
    return (uint32_t)Vec | (DelivMode << 8) | (Shorthand << 18) | (AssertLevel ? LNTVMM_ICR_LEVEL_ASSERT : 0U);
}

int main(void)
{
    LNTVMM_SMP_CLUSTER Cl;
    uint32_t Vec = 0;

    /* 1. Bounds & initialization checks */
    HOST_CHECK(LntVmmSmpClusterInit(&Cl, 0U) == 0);
    HOST_CHECK(LntVmmSmpClusterInit(&Cl, LNTVMM_SMP_MAX_VCPUS + 1U) == 0);
    HOST_CHECK(LntVmmSmpClusterInit(&Cl, 4U) == 1);

    /* BSP (0) is online; APs (1..3) start in WAIT_FOR_INIT */
    HOST_CHECK(LntVmmSmpCountOnline(&Cl) == 1U);
    HOST_CHECK(LntVmmSmpIsVcpuOnline(&Cl, 0U) == 1);
    HOST_CHECK(LntVmmSmpIsVcpuOnline(&Cl, 1U) == 0);
    HOST_CHECK(LntVmmSmpIsVcpuOnline(&Cl, 3U) == 0);

    /* Negative: SIPI before INIT MUST fail; out-of-range APIC ID MUST fail */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x08U, LNTVMM_ICR_DELIV_SIPI, LNTVMM_ICR_SHORTHAND_NONE, 1), 1U) == 0);
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x08U, LNTVMM_ICR_DELIV_INIT, LNTVMM_ICR_SHORTHAND_NONE, 1), 4U) == 0);
    /* Negative: INIT/SIPI to self via SELF or ALL_INC shorthand MUST fail */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x00U, LNTVMM_ICR_DELIV_INIT, LNTVMM_ICR_SHORTHAND_SELF, 1), 0U) == 0);
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x08U, LNTVMM_ICR_DELIV_SIPI, LNTVMM_ICR_SHORTHAND_ALL_INC, 1), 0U) == 0);
    /* Negative: Fixed IPI to offline AP must fail; vector < 0x10 must fail */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0xFDU, LNTVMM_ICR_DELIV_FIXED, LNTVMM_ICR_SHORTHAND_NONE, 1), 1U) == 0);
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x0FU, LNTVMM_ICR_DELIV_FIXED, LNTVMM_ICR_SHORTHAND_SELF, 1), 0U) == 0);

    /* 2. Broadcast INIT (ALL_EXC) -> APs 1..3 enter WAIT_FOR_SIPI; BSP stays online */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x00U, LNTVMM_ICR_DELIV_INIT, LNTVMM_ICR_SHORTHAND_ALL_EXC, 1), 0U) == 3);
    HOST_CHECK(Cl.Vcpus[1].ApState == LNTVMM_AP_STATE_WAIT_FOR_SIPI);
    HOST_CHECK(Cl.Vcpus[2].ApState == LNTVMM_AP_STATE_WAIT_FOR_SIPI);
    HOST_CHECK(Cl.Vcpus[3].ApState == LNTVMM_AP_STATE_WAIT_FOR_SIPI);
    HOST_CHECK(LntVmmSmpIsVcpuOnline(&Cl, 0U) == 1);

    /* 3. Broadcast SIPI (vector 0x08 -> real-mode trampoline CS=0x0800, Base=0x8000, RIP=0) brings up all 3 APs */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x08U, LNTVMM_ICR_DELIV_SIPI, LNTVMM_ICR_SHORTHAND_ALL_EXC, 1), 0U) == 3);
    HOST_CHECK(LntVmmSmpCountOnline(&Cl) == 4U);
    HOST_CHECK(Cl.TotalSipiStarts == 3ULL);
    HOST_CHECK(Cl.Vcpus[2].Vcpu.Regs.CsSelector == 0x0800U && Cl.Vcpus[2].Vcpu.Regs.CsBase == 0x8000ULL && Cl.Vcpus[2].Vcpu.Regs.Rip == 0ULL);

    /* Duplicate SIPI to already-running AP is ignored (returns 0) */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x09U, LNTVMM_ICR_DELIV_SIPI, LNTVMM_ICR_SHORTHAND_NONE, 1), 2U) == 0);
    HOST_CHECK(Cl.Vcpus[2].Vcpu.Regs.CsBase == 0x8000ULL);

    /* 4. Unicast reschedule IPI (vector 0xFD) from BSP to AP 2 wakes halted AP and delivers exact vector */
    Cl.Vcpus[2].Vcpu.Halted = 1U;
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0xFDU, LNTVMM_ICR_DELIV_FIXED, LNTVMM_ICR_SHORTHAND_NONE, 1), 2U) == 1);
    HOST_CHECK(Cl.Vcpus[2].Vcpu.Halted == 0U);
    HOST_CHECK(LntVmmSmpConsumeNextIrq(&Cl, 2U, &Vec) == 1 && Vec == 0xFDU);
    HOST_CHECK(LntVmmApicEoiHighest(&Cl.Vcpus[2].Vcpu.Apic) == 0xFD);

    /* 5. Broadcast TLB shootdown IPI (ALL_EXC, vector 0xFC) reaches APs 1,2,3 but NOT BSP 0 */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0xFCU, LNTVMM_ICR_DELIV_FIXED, LNTVMM_ICR_SHORTHAND_ALL_EXC, 1), 0U) == 3);
    HOST_CHECK(LntVmmSmpConsumeNextIrq(&Cl, 0U, &Vec) == 0);
    HOST_CHECK(LntVmmSmpConsumeNextIrq(&Cl, 1U, &Vec) == 1 && Vec == 0xFCU);
    HOST_CHECK(LntVmmSmpConsumeNextIrq(&Cl, 2U, &Vec) == 1 && Vec == 0xFCU);
    HOST_CHECK(LntVmmSmpConsumeNextIrq(&Cl, 3U, &Vec) == 1 && Vec == 0xFCU);

    /* 6. NMI broadcast sets NmiPendingMask on all online vCPUs */
    HOST_CHECK(LntVmmSmpDeliverIcr(&Cl, 0U, MakeIcr(0x00U, LNTVMM_ICR_DELIV_NMI, LNTVMM_ICR_SHORTHAND_ALL_INC, 1), 0U) == 4);
    HOST_CHECK(Cl.NmiPendingMask == 0x0FU);

    return HOST_CHECK_DONE();
}
