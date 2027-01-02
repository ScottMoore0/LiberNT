/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Multi-vCPU SMP cluster APIC INIT/SIPI bring-up and IPI delivery
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVMM_SMP_APIC_H_
#define _LNTVMM_SMP_APIC_H_

#include <stdint.h>
#include <stddef.h>
#include "runloop.h"

#define LNTVMM_SMP_MAX_VCPUS            16U

/* xAPIC / x2APIC ICR delivery modes (bits 10:8) */
#define LNTVMM_ICR_DELIV_FIXED          0U
#define LNTVMM_ICR_DELIV_LOWEST         1U
#define LNTVMM_ICR_DELIV_SMI            2U
#define LNTVMM_ICR_DELIV_NMI            4U
#define LNTVMM_ICR_DELIV_INIT           5U
#define LNTVMM_ICR_DELIV_SIPI           6U

/* xAPIC / x2APIC ICR destination shorthands (bits 19:18) */
#define LNTVMM_ICR_SHORTHAND_NONE       0U
#define LNTVMM_ICR_SHORTHAND_SELF       1U
#define LNTVMM_ICR_SHORTHAND_ALL_INC    2U
#define LNTVMM_ICR_SHORTHAND_ALL_EXC    3U

#define LNTVMM_ICR_LEVEL_ASSERT         (1U << 14)

typedef struct _LNTVMM_SMP_CLUSTER
{
    uint32_t VcpuCount;
    uint32_t OnlineMask;
    uint32_t NmiPendingMask;
    uint64_t TotalIpisDelivered;
    uint64_t TotalSipiStarts;
    LNTVMM_VCPU_RUNTIME Vcpus[LNTVMM_SMP_MAX_VCPUS];
} LNTVMM_SMP_CLUSTER;

int LntVmmSmpClusterInit(LNTVMM_SMP_CLUSTER *Cluster, uint32_t VcpuCount);

int LntVmmSmpDeliverIcr(LNTVMM_SMP_CLUSTER *Cluster,
                        uint32_t SourceVcpu,
                        uint32_t IcrLow,
                        uint32_t DestApicId);

int LntVmmSmpConsumeNextIrq(LNTVMM_SMP_CLUSTER *Cluster,
                            uint32_t VcpuIndex,
                            uint32_t *VectorOut);

int LntVmmSmpIsVcpuOnline(const LNTVMM_SMP_CLUSTER *Cluster, uint32_t VcpuIndex);
uint32_t LntVmmSmpCountOnline(const LNTVMM_SMP_CLUSTER *Cluster);

#endif /* _LNTVMM_SMP_APIC_H_ */
