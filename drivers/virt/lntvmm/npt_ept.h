/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     4-level hardware AMD-V NPT & Intel VT-x EPT page tables, VMCB layout, and assembly hooks
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LNTVMM_NPT_EPT_H_
#define _LNTVMM_NPT_EPT_H_

#include <stdint.h>
#include <stddef.h>
#include <libernt/drivers/lntvmm.h>

/* AMD-V NPT PTE bits (AMD APM Vol 2 §15.25) */
#define NPT_P        (1ULL << 0)
#define NPT_RW       (1ULL << 1)
#define NPT_US       (1ULL << 2)
#define NPT_NX       (1ULL << 63)
#define NPT_ADDR_MASK 0x000FFFFFFFFFF000ULL

/* Intel VT-x EPT PTE bits (Intel SDM Vol 3 §29.3.2) */
#define EPT_R        (1ULL << 0)
#define EPT_W        (1ULL << 1)
#define EPT_X        (1ULL << 2)
#define EPT_MEM_WB   (6ULL << 3)
#define EPT_ADDR_MASK 0x000FFFFFFFFFF000ULL

#define LNTVMM_PT_POOL_PAGES 256U

typedef struct _LNTVMM_PT_PAGE
{
    uint64_t Entries[512];
} LNTVMM_PT_PAGE;

typedef struct _LNTVMM_SLAT_CTX
{
    uint32_t IsEpt; /* 0 = AMD-V NPT, 1 = Intel VT-x EPT */
    uint32_t UsedPages;
    uint64_t PoolPhysicalBase; /* Physical address of Pages[0] when backed by contiguous memory */
    LNTVMM_PT_PAGE *Pages;     /* Array of LNTVMM_PT_POOL_PAGES 4KiB-aligned pages */
} LNTVMM_SLAT_CTX;

/* AMD-V VMCB exact architectural layout (AMD APM Vol 2 Appendix B, 4096 bytes) */
typedef struct _AMD_VMCB_SEG
{
    uint16_t Selector;
    uint16_t Attrib;
    uint32_t Limit;
    uint64_t Base;
} AMD_VMCB_SEG;

typedef struct _AMD_VMCB
{
    /* Control Area: 0x000 - 0x3FF */
    uint32_t InterceptCr;        /* 0x000 */
    uint32_t InterceptDr;        /* 0x004 */
    uint32_t InterceptException; /* 0x008 */
    uint32_t InterceptMisc1;     /* 0x00C */
    uint32_t InterceptMisc2;     /* 0x010 */
    uint8_t  Reserved0[0x03C - 0x014];
    uint16_t PauseFilterThresh;  /* 0x03C */
    uint16_t PauseFilterCount;   /* 0x03E */
    uint64_t IopmBasePa;         /* 0x040 */
    uint64_t MsrpmBasePa;        /* 0x048 */
    uint64_t TscOffset;          /* 0x050 */
    uint32_t GuestAsid;          /* 0x058 */
    uint8_t  TlbControl;         /* 0x05C */
    uint8_t  Reserved1[3];
    uint64_t VIntr;              /* 0x060 */
    uint64_t InterruptShadow;    /* 0x068 */
    uint64_t ExitCode;           /* 0x070 */
    uint64_t ExitInfo1;          /* 0x078 */
    uint64_t ExitInfo2;          /* 0x080 */
    uint64_t ExitIntInfo;        /* 0x088 */
    uint64_t NpEnable;           /* 0x090 */
    uint8_t  Reserved2[0x0A8 - 0x098];
    uint64_t EventInj;           /* 0x0A8 */
    uint64_t NCr3;               /* 0x0B0 */
    uint64_t LbrVirt;            /* 0x0B8 */
    uint64_t VmcbClean;          /* 0x0C0 */
    uint64_t NextRip;            /* 0x0C8 */
    uint8_t  Reserved3[0x400 - 0x0D0];

    /* State Save Area: 0x400 - 0xFFF */
    AMD_VMCB_SEG Es;             /* 0x400 */
    AMD_VMCB_SEG Cs;             /* 0x410 */
    AMD_VMCB_SEG Ss;             /* 0x420 */
    AMD_VMCB_SEG Ds;             /* 0x430 */
    AMD_VMCB_SEG Fs;             /* 0x440 */
    AMD_VMCB_SEG Gs;             /* 0x450 */
    AMD_VMCB_SEG Gdtr;           /* 0x460 */
    AMD_VMCB_SEG Ldtr;           /* 0x470 */
    AMD_VMCB_SEG Idtr;           /* 0x480 */
    AMD_VMCB_SEG Tr;             /* 0x490 */
    uint8_t  Reserved4[0x4CB - 0x4A0];
    uint8_t  Cpl;                /* 0x4CB */
    uint32_t Reserved5;          /* 0x4CC */
    uint64_t Efer;               /* 0x4D0 */
    uint8_t  Reserved6[0x548 - 0x4D8];
    uint64_t Cr4;                /* 0x548 */
    uint64_t Cr3;                /* 0x550 */
    uint64_t Cr0;                /* 0x558 */
    uint64_t Dr7;                /* 0x560 */
    uint64_t Dr6;                /* 0x568 */
    uint64_t Rflags;             /* 0x570 */
    uint64_t Rip;                /* 0x578 */
    uint8_t  Reserved7[0x5D8 - 0x580];
    uint64_t Rsp;                /* 0x5D8 */
    uint8_t  Reserved8[0x5F8 - 0x5E0];
    uint64_t Rax;                /* 0x5F8 */
    uint8_t  Reserved9[0x1000 - 0x600];
} AMD_VMCB;

/* InterceptMisc1 / InterceptMisc2 bits (AMD APM Vol 2 Appendix B) */
#define SVM_INTERCEPT_CPUID  (1U << 18)
#define SVM_INTERCEPT_HLT    (1U << 24)
#define SVM_INTERCEPT_IOIO   (1U << 27)
#define SVM_INTERCEPT_MSR    (1U << 28)
#define SVM_INTERCEPT_SHUTDOWN (1U << 31)
#define SVM_INTERCEPT2_VMRUN (1U << 0)

/* 4-level SLAT (NPT / EPT) functions */
int LntVmmSlatInit(LNTVMM_SLAT_CTX *Slat, LNTVMM_PT_PAGE *PagePool, uint64_t PoolPhysBase, uint32_t IsEpt);
int LntVmmSlatMapPage(LNTVMM_SLAT_CTX *Slat, uint64_t Gpa, uint64_t Hpa, uint32_t Flags);
int LntVmmSlatUnmapPage(LNTVMM_SLAT_CTX *Slat, uint64_t Gpa);
int LntVmmSlatTranslate(const LNTVMM_SLAT_CTX *Slat, uint64_t Gpa, uint32_t RequiredFlags, uint64_t *HpaOut);
uint64_t LntVmmSlatBuildEptp(const LNTVMM_SLAT_CTX *Slat);

/* AMD-V VMCB initialization & synchronization */
void LntVmmVmcbInit(AMD_VMCB *Vmcb, const LNTVMM_VCPU_REGS *Regs, uint64_t NptRootPa);
void LntVmmVmcbSyncOut(const AMD_VMCB *Vmcb, LNTVMM_VCPU_REGS *Regs, LNTVMM_EXIT_CONTEXT *ExitOut);

/* Ring-0 hardware virtualization assembly trampolines (svm_vmx_asm.S) */
void LntSvmRunGuest(uint64_t VmcbPa, LNTVMM_VCPU_REGS *Regs);
uint64_t LntVmxOn(uint64_t VmxonPa);
uint64_t LntVmxOff(void);
uint64_t LntVmxClear(uint64_t VmcsPa);
uint64_t LntVmxPtrLd(uint64_t VmcsPa);
uint64_t LntVmxWrite(uint64_t Field, uint64_t Value);
uint64_t LntVmxRead(uint64_t Field, uint64_t *ValueOut);

#endif /* _LNTVMM_NPT_EPT_H_ */
