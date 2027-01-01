/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Shared IOCTL ABI, partition/vCPU/GPA/EPT-NPT and virtual LAPIC definitions
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LIBERNT_DRIVERS_LNTVMM_H_
#define _LIBERNT_DRIVERS_LNTVMM_H_

#include <stdint.h>
#include <stddef.h>

#define LNTVMM_MAX_PARTITIONS    16U
#define LNTVMM_MAX_VCPUS         16U
#define LNTVMM_MAX_GPA_REGIONS   64U
#define LNTVMM_PAGE_SIZE         4096U

#define LNTVMM_BACKEND_NONE      0U
#define LNTVMM_BACKEND_INTEL_VMX 1U
#define LNTVMM_BACKEND_AMD_SVM   2U

#define LNTVMM_GPA_READ          0x01U
#define LNTVMM_GPA_WRITE         0x02U
#define LNTVMM_GPA_EXECUTE       0x04U

#define LNTVMM_EXIT_NONE         0x0000U
#define LNTVMM_EXIT_MEMORY       0x0001U
#define LNTVMM_EXIT_IO_PORT      0x0002U
#define LNTVMM_EXIT_UNRECOVERABLE 0x0004U
#define LNTVMM_EXIT_MSR          0x0005U
#define LNTVMM_EXIT_CPUID        0x0006U
#define LNTVMM_EXIT_EXCEPTION    0x0007U
#define LNTVMM_EXIT_HALT         0x0008U
#define LNTVMM_EXIT_CANCELED     0x2001U

typedef struct _LNTVMM_CAPABILITY
{
    uint32_t Version;
    uint32_t HypervisorPresent;
    uint32_t BackendType;
    uint32_t NestedPaging;
    uint32_t MaxPartitions;
    uint32_t MaxVcpusPerPartition;
    uint64_t Features;
} LNTVMM_CAPABILITY;

typedef struct _LNTVMM_GPA_REGION
{
    uint64_t GuestPhysicalAddress;
    uint64_t HostVirtualAddress;
    uint64_t SizeInBytes;
    uint32_t Flags;
    uint32_t InUse;
} LNTVMM_GPA_REGION;

typedef struct _LNTVMM_VCPU_REGS
{
    uint64_t Rax, Rbx, Rcx, Rdx;
    uint64_t Rsi, Rdi, Rbp, Rsp;
    uint64_t R8, R9, R10, R11, R12, R13, R14, R15;
    uint64_t Rip, Rflags;
    uint64_t Cr0, Cr2, Cr3, Cr4, Efer;
    uint64_t CsBase, DsBase, EsBase, SsBase, FsBase, GsBase;
    uint32_t CsLimit, DsLimit, EsLimit, SsLimit;
    uint16_t CsSelector, DsSelector, EsSelector, SsSelector, FsSelector, GsSelector;
    uint16_t Reserved[2];
} LNTVMM_VCPU_REGS;

typedef struct _LNTVMM_EXIT_CONTEXT
{
    uint32_t ExitReason;
    uint32_t InstructionLength;
    uint64_t Rip;
    uint64_t Rflags;
    union {
        struct {
            uint64_t Gpa;
            uint64_t Gva;
            uint32_t AccessType;
            uint32_t Reserved;
        } Memory;
        struct {
            uint16_t PortNumber;
            uint8_t AccessSize;
            uint8_t IsWrite;
            uint32_t Reserved;
            uint64_t Rax;
        } IoPort;
        struct {
            uint32_t MsrNumber;
            uint32_t IsWrite;
            uint64_t Rax;
            uint64_t Rdx;
        } Msr;
        struct {
            uint64_t Rax, Rbx, Rcx, Rdx;
        } Cpuid;
    } u;
} LNTVMM_EXIT_CONTEXT;

typedef struct _LNTVMM_LAPIC
{
    uint32_t Irr[8];
    uint32_t Isr[8];
    uint32_t Tpr;
    uint32_t Svr;
    uint32_t ApicId;
    uint32_t TimerLvt;
    uint32_t TimerInitCount;
    uint32_t TimerCurrentCount;
} LNTVMM_LAPIC;

typedef struct _LNTVMM_VCPU
{
    uint32_t Active;
    uint32_t VpIndex;
    uint32_t Halted;
    uint32_t CancelRequested;
    LNTVMM_VCPU_REGS Regs;
    LNTVMM_LAPIC Apic;
    LNTVMM_EXIT_CONTEXT LastExit;
} LNTVMM_VCPU;

typedef struct _LNTVMM_PARTITION
{
    uint32_t Active;
    uint32_t SetupDone;
    uint32_t PartitionId;
    uint32_t ProcessorCount;
    LNTVMM_GPA_REGION Regions[LNTVMM_MAX_GPA_REGIONS];
    LNTVMM_VCPU Vcpus[LNTVMM_MAX_VCPUS];
} LNTVMM_PARTITION;

typedef struct _LNTVMM_PARTITION_REQ
{
    uint32_t PartitionId;
    uint32_t ProcessorCount;
} LNTVMM_PARTITION_REQ;

typedef struct _LNTVMM_GPA_REQ
{
    uint32_t PartitionId;
    uint32_t Flags;
    uint64_t GuestPhysicalAddress;
    uint64_t HostVirtualAddress;
    uint64_t SizeInBytes;
} LNTVMM_GPA_REQ;

typedef struct _LNTVMM_VCPU_REQ
{
    uint32_t PartitionId;
    uint32_t VpIndex;
} LNTVMM_VCPU_REQ;

typedef struct _LNTVMM_REGS_REQ
{
    uint32_t PartitionId;
    uint32_t VpIndex;
    LNTVMM_VCPU_REGS Regs;
} LNTVMM_REGS_REQ;

typedef struct _LNTVMM_RUN_REQ
{
    uint32_t PartitionId;
    uint32_t VpIndex;
    LNTVMM_EXIT_CONTEXT Exit;
} LNTVMM_RUN_REQ;

typedef struct _LNTVMM_INTR_REQ
{
    uint32_t PartitionId;
    uint32_t VpIndex;
    uint32_t Vector;
    uint32_t TriggerMode;
} LNTVMM_INTR_REQ;

#ifndef CTL_CODE
#define FILE_DEVICE_UNKNOWN 0x00000022
#define METHOD_BUFFERED     0
#define FILE_READ_ACCESS    0x0001
#define FILE_WRITE_ACCESS   0x0002
#define CTL_CODE(t,f,m,a)   (((t) << 16) | ((a) << 14) | ((f) << 2) | (m))
#endif

#define IOCTL_LNTVMM_GET_CAPABILITY    CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA00, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_LNTVMM_CREATE_PARTITION  CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA01, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_DELETE_PARTITION  CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA02, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_SETUP_PARTITION   CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA03, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_MAP_GPA_RANGE     CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA04, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_UNMAP_GPA_RANGE   CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA05, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_CREATE_VCPU       CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA06, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_DELETE_VCPU       CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA07, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_GET_REGISTERS     CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA08, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_SET_REGISTERS     CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA09, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_RUN_VCPU          CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA0A, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)
#define IOCTL_LNTVMM_REQUEST_INTERRUPT CTL_CODE(FILE_DEVICE_UNKNOWN, 0xA0B, METHOD_BUFFERED, FILE_WRITE_ACCESS)

/* Arch-neutral VMM core API */
void LntVmmPartitionInit(LNTVMM_PARTITION *Part, uint32_t PartitionId);
int LntVmmMapGpaRange(LNTVMM_PARTITION *Part, uint64_t Gpa, uint64_t Hva, uint64_t Size, uint32_t Flags);
int LntVmmUnmapGpaRange(LNTVMM_PARTITION *Part, uint64_t Gpa, uint64_t Size);
int LntVmmTranslateGpa(const LNTVMM_PARTITION *Part, uint64_t Gpa, uint32_t RequiredFlags, uint64_t *HvaOut);
int LntVmmCreateVcpu(LNTVMM_PARTITION *Part, uint32_t VpIndex);
int LntVmmDeleteVcpu(LNTVMM_PARTITION *Part, uint32_t VpIndex);

/* Virtual LAPIC API */
void LntVmmApicInit(LNTVMM_LAPIC *Apic, uint32_t ApicId);
int LntVmmApicQueueInterrupt(LNTVMM_LAPIC *Apic, uint32_t Vector);
int LntVmmApicDeliverNext(LNTVMM_LAPIC *Apic, uint32_t *VectorOut);
void LntVmmApicEoi(LNTVMM_LAPIC *Apic);

/* Arch backend contract (implemented by arch_amd64.c / arch_stub.c) */
void LntVmmArchQueryCapability(LNTVMM_CAPABILITY *Cap);
uint32_t LntVmmDecodeSvmExit(uint64_t SvmExitCode);
uint32_t LntVmmDecodeVmxExit(uint32_t VmxExitReason);
int LntVmmArchRunVcpu(LNTVMM_PARTITION *Part, LNTVMM_VCPU *Vcpu, LNTVMM_EXIT_CONTEXT *ExitOut);

#endif /* _LIBERNT_DRIVERS_LNTVMM_H_ */
