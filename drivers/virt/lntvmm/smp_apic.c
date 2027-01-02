/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Multi-vCPU SMP cluster APIC INIT/SIPI bring-up and IPI delivery
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "smp_apic.h"

int LntVmmSmpClusterInit(LNTVMM_SMP_CLUSTER *Cluster, uint32_t VcpuCount)
{
    uint32_t i;

    if (!Cluster || VcpuCount == 0U || VcpuCount > LNTVMM_SMP_MAX_VCPUS)
        return 0;

    memset(Cluster, 0, sizeof(*Cluster));
    Cluster->VcpuCount = VcpuCount;
    for (i = 0; i < VcpuCount; ++i)
        LntVmmRuntimeInit(&Cluster->Vcpus[i], i);

    /* BSP (vCPU 0) starts online; APs (1..N-1) wait for INIT -> SIPI */
    Cluster->OnlineMask = 1U;
    return 1;
}

static int DeliverToTarget(LNTVMM_SMP_CLUSTER *Cluster,
                           uint32_t TargetIdx,
                           uint32_t DelivMode,
                           uint8_t Vector,
                           uint32_t IcrLow)
{
    LNTVMM_VCPU_RUNTIME *Target = &Cluster->Vcpus[TargetIdx];

    switch (DelivMode)
    {
        case LNTVMM_ICR_DELIV_FIXED:
        case LNTVMM_ICR_DELIV_LOWEST:
            if (Vector < 0x10U)
                return 0;
            if (Target->ApState != LNTVMM_AP_STATE_RUNNING)
                return 0;
            if (!LntVmmApicQueueInterrupt(&Target->Vcpu.Apic, Vector))
                return 0;
            Target->Vcpu.Halted = 0U;
            Cluster->TotalIpisDelivered++;
            return 1;

        case LNTVMM_ICR_DELIV_NMI:
            if (Target->ApState != LNTVMM_AP_STATE_RUNNING)
                return 0;
            Cluster->NmiPendingMask |= (1U << TargetIdx);
            Target->Vcpu.Halted = 0U;
            Cluster->TotalIpisDelivered++;
            return 1;

        case LNTVMM_ICR_DELIV_INIT:
            /* Level de-assert INIT is a no-op ack on x86 APIC */
            if ((IcrLow & LNTVMM_ICR_LEVEL_ASSERT) == 0U)
                return 1;
            if (!LntVmmSendInitIpi(Target))
                return 0;
            Cluster->OnlineMask &= ~(1U << TargetIdx);
            Cluster->NmiPendingMask &= ~(1U << TargetIdx);
            Cluster->TotalIpisDelivered++;
            return 1;

        case LNTVMM_ICR_DELIV_SIPI:
            if (!LntVmmSendSipi(Target, Vector))
                return 0;
            Cluster->OnlineMask |= (1U << TargetIdx);
            Cluster->TotalSipiStarts++;
            Cluster->TotalIpisDelivered++;
            return 1;

        default:
            return 0;
    }
}

int LntVmmSmpDeliverIcr(LNTVMM_SMP_CLUSTER *Cluster,
                        uint32_t SourceVcpu,
                        uint32_t IcrLow,
                        uint32_t DestApicId)
{
    uint8_t Vector = (uint8_t)(IcrLow & 0xFFU);
    uint32_t DelivMode = (IcrLow >> 8) & 0x7U;
    uint32_t Shorthand = (IcrLow >> 18) & 0x3U;
    uint32_t i;
    int Delivered = 0;

    if (!Cluster || SourceVcpu >= Cluster->VcpuCount)
        return 0;

    /* Disallow INIT/SIPI to self via SELF shorthand */
    if (Shorthand == LNTVMM_ICR_SHORTHAND_SELF)
    {
        if (DelivMode == LNTVMM_ICR_DELIV_INIT || DelivMode == LNTVMM_ICR_DELIV_SIPI)
            return 0;
        return DeliverToTarget(Cluster, SourceVcpu, DelivMode, Vector, IcrLow);
    }

    if (Shorthand == LNTVMM_ICR_SHORTHAND_NONE)
    {
        if (DestApicId >= Cluster->VcpuCount)
            return 0;
        return DeliverToTarget(Cluster, DestApicId, DelivMode, Vector, IcrLow);
    }

    if (Shorthand == LNTVMM_ICR_SHORTHAND_ALL_INC)
    {
        if (DelivMode == LNTVMM_ICR_DELIV_INIT || DelivMode == LNTVMM_ICR_DELIV_SIPI)
            return 0;
        for (i = 0; i < Cluster->VcpuCount; ++i)
        {
            if (DeliverToTarget(Cluster, i, DelivMode, Vector, IcrLow))
                Delivered++;
        }
        return Delivered;
    }

    /* LNTVMM_ICR_SHORTHAND_ALL_EXC */
    for (i = 0; i < Cluster->VcpuCount; ++i)
    {
        if (i == SourceVcpu)
            continue;
        if (DeliverToTarget(Cluster, i, DelivMode, Vector, IcrLow))
            Delivered++;
    }
    return Delivered;
}

int LntVmmSmpConsumeNextIrq(LNTVMM_SMP_CLUSTER *Cluster,
                            uint32_t VcpuIndex,
                            uint32_t *VectorOut)
{
    if (!Cluster || !VectorOut || VcpuIndex >= Cluster->VcpuCount)
        return 0;
    if (Cluster->Vcpus[VcpuIndex].ApState != LNTVMM_AP_STATE_RUNNING)
        return 0;
    return LntVmmApicDeliverNext(&Cluster->Vcpus[VcpuIndex].Vcpu.Apic, VectorOut);
}

int LntVmmSmpIsVcpuOnline(const LNTVMM_SMP_CLUSTER *Cluster, uint32_t VcpuIndex)
{
    if (!Cluster || VcpuIndex >= Cluster->VcpuCount)
        return 0;
    return ((Cluster->OnlineMask & (1U << VcpuIndex)) != 0U) &&
           (Cluster->Vcpus[VcpuIndex].ApState == LNTVMM_AP_STATE_RUNNING);
}

uint32_t LntVmmSmpCountOnline(const LNTVMM_SMP_CLUSTER *Cluster)
{
    uint32_t i, Count = 0;
    if (!Cluster)
        return 0;
    for (i = 0; i < Cluster->VcpuCount; ++i)
    {
        if (LntVmmSmpIsVcpuOnline(Cluster, i))
            Count++;
    }
    return Count;
}
