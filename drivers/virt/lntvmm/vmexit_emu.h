/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VMEXIT CPUID, MSR, IOIO, and LAPIC interrupt injection engine
 */

#ifndef _LNTVMM_VMEXIT_EMU_H_
#define _LNTVMM_VMEXIT_EMU_H_

#include <stdint.h>
#include <stddef.h>
#include <libernt/drivers/lntvmm.h>
#include "npt_ept.h"

#define LNTVMM_MSR_IA32_APIC_BASE       0x0000001BU
#define LNTVMM_MSR_IA32_PAT             0x00000277U
#define LNTVMM_MSR_IA32_EFER            0xC0000080U
#define LNTVMM_MSR_IA32_STAR            0xC0000081U
#define LNTVMM_MSR_IA32_LSTAR           0xC0000082U
#define LNTVMM_MSR_IA32_CSTAR           0xC0000083U
#define LNTVMM_MSR_IA32_SFMASK          0xC0000084U
#define LNTVMM_MSR_IA32_FS_BASE         0xC0000100U
#define LNTVMM_MSR_IA32_GS_BASE         0xC0000101U
#define LNTVMM_MSR_IA32_KERNEL_GS_BASE  0xC0000102U
#define LNTVMM_MSR_IA32_TSC_AUX         0xC0000103U

/* AMD APM Vol 2 §15.10.2 IOIO EXITINFO1 bits */
#define SVM_IOIO_TYPE_IN    (1ULL << 0)
#define SVM_IOIO_STR_MASK   (1ULL << 2)
#define SVM_IOIO_REP_MASK   (1ULL << 3)
#define SVM_IOIO_SZ8_MASK   (1ULL << 4)
#define SVM_IOIO_SZ16_MASK  (1ULL << 5)
#define SVM_IOIO_SZ32_MASK  (1ULL << 6)
#define SVM_IOIO_PORT_SHIFT 16

/* AMD APM Vol 2 §15.20 EVENTINJ bits */
#define SVM_EVENTINJ_TYPE_INTR  (0ULL << 8)
#define SVM_EVENTINJ_TYPE_NMI   (2ULL << 8)
#define SVM_EVENTINJ_TYPE_EXCP  (3ULL << 8)
#define SVM_EVENTINJ_VALID      (1ULL << 31)

typedef struct _LNTVMM_MSR_STATE
{
    uint64_t ApicBase;
    uint64_t Pat;
    uint64_t Star;
    uint64_t Lstar;
    uint64_t Cstar;
    uint64_t Sfmask;
    uint64_t KernelGsBase;
    uint64_t TscAux;
} LNTVMM_MSR_STATE;

void LntVmmMsrStateInit(LNTVMM_MSR_STATE *State, uint32_t VpIndex);
void LntVmmEmulateCpuid(uint32_t Leaf, uint32_t Subleaf, uint32_t VpIndex, uint32_t MaxVcpus,
                        uint32_t *Eax, uint32_t *Ebx, uint32_t *Ecx, uint32_t *Edx);
int LntVmmEmulateMsrRead(const LNTVMM_VCPU *Vcpu, const LNTVMM_MSR_STATE *Msr, uint32_t Index, uint64_t *ValueOut);
int LntVmmEmulateMsrWrite(LNTVMM_VCPU *Vcpu, LNTVMM_MSR_STATE *Msr, uint32_t Index, uint64_t Value);
int LntVmmDecodeSvmIoInfo(uint64_t ExitInfo1, uint16_t *PortOut, uint8_t *SizeOut, uint8_t *IsWriteOut);
int LntVmmVmcbInjectPendingIrq(AMD_VMCB *Vmcb, LNTVMM_VCPU *Vcpu);
int LntVmmHandleExit(LNTVMM_VCPU *Vcpu, LNTVMM_MSR_STATE *Msr, uint32_t MaxVcpus,
                     LNTVMM_EXIT_CONTEXT *ExitCtx);

#endif /* _LNTVMM_VMEXIT_EMU_H_ */
