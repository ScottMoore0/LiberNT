/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify lntvmm partition/vCPU lifecycle, GPA mapping/translation, LAPIC, and VMX/SVM exit decoding
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define HOSTWDK_BUILD 1
#include "drivers/virt/lntvmm/vmm_core.c"
#include "drivers/virt/lntvmm/arch_amd64.c"
#include <hostcheck.h>

int main(void)
{
    LNTVMM_PARTITION Part;
    uint64_t Hva = 0;
    uint32_t Vec = 0;

    /* 1. Partition & GPA mapping / overlap rejection / permission checks */
    LntVmmPartitionInit(&Part, 1);
    Part.ProcessorCount = 4;
    Part.SetupDone = 1;

    HOST_CHECK(LntVmmMapGpaRange(&Part, 0x00100000ULL, 0x7F000000ULL, 0x200000ULL,
                                 LNTVMM_GPA_READ | LNTVMM_GPA_WRITE | LNTVMM_GPA_EXECUTE) == 1);
    /* Overlapping GPA rejected */
    HOST_CHECK(LntVmmMapGpaRange(&Part, 0x00180000ULL, 0x7F200000ULL, 0x10000ULL, LNTVMM_GPA_READ) == 0);
    /* Unaligned rejected */
    HOST_CHECK(LntVmmMapGpaRange(&Part, 0x00400001ULL, 0x7F300000ULL, 0x1000ULL, LNTVMM_GPA_READ) == 0);

    HOST_CHECK(LntVmmTranslateGpa(&Part, 0x00101234ULL, LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE, &Hva) == 1);
    HOST_CHECK(Hva == 0x7F001234ULL);

    /* Read-only ROM region rejects write */
    HOST_CHECK(LntVmmMapGpaRange(&Part, 0xFFFF0000ULL, 0x7E000000ULL, 0x10000ULL,
                                 LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE) == 1);
    HOST_CHECK(LntVmmTranslateGpa(&Part, 0xFFFF0000ULL, LNTVMM_GPA_WRITE, &Hva) == 0);
    HOST_CHECK(LntVmmTranslateGpa(&Part, 0xFFFF0000ULL, LNTVMM_GPA_READ, &Hva) == 1);
    HOST_CHECK(LntVmmUnmapGpaRange(&Part, 0xFFFF0000ULL, 0x10000ULL) == 1);
    HOST_CHECK(LntVmmTranslateGpa(&Part, 0xFFFF0000ULL, LNTVMM_GPA_READ, &Hva) == 0);

    /* 2. vCPU architectural reset state */
    HOST_CHECK(LntVmmCreateVcpu(&Part, 0) == 1);
    HOST_CHECK(LntVmmCreateVcpu(&Part, 0) == 0); /* duplicate rejected */
    HOST_CHECK(Part.Vcpus[0].Regs.Rip == 0xFFF0ULL && Part.Vcpus[0].Regs.CsSelector == 0xF000);

    /* 3. Virtual LAPIC priority arbitration + TPR masking + EOI */
    HOST_CHECK(LntVmmApicQueueInterrupt(&Part.Vcpus[0].Apic, 0x20) == 1);
    HOST_CHECK(LntVmmApicQueueInterrupt(&Part.Vcpus[0].Apic, 0x41) == 1);
    HOST_CHECK(LntVmmApicQueueInterrupt(&Part.Vcpus[0].Apic, 5) == 0); /* reserved vector rejected */
    HOST_CHECK(LntVmmApicDeliverNext(&Part.Vcpus[0].Apic, &Vec) == 1 && Vec == 0x41);
    /* Lower priority 0x20 blocked while 0x41 is in ISR */
    HOST_CHECK(LntVmmApicDeliverNext(&Part.Vcpus[0].Apic, &Vec) == 0);
    LntVmmApicEoi(&Part.Vcpus[0].Apic);
    HOST_CHECK(LntVmmApicDeliverNext(&Part.Vcpus[0].Apic, &Vec) == 1 && Vec == 0x20);
    LntVmmApicEoi(&Part.Vcpus[0].Apic);

    /* 4. AMD-V SVM & Intel VT-x VMCS exit reason decoding */
    HOST_CHECK(LntVmmDecodeSvmExit(SVM_EXIT_CPUID) == LNTVMM_EXIT_CPUID);
    HOST_CHECK(LntVmmDecodeSvmExit(SVM_EXIT_NPF) == LNTVMM_EXIT_MEMORY);
    HOST_CHECK(LntVmmDecodeSvmExit(SVM_EXIT_IOIO) == LNTVMM_EXIT_IO_PORT);
    HOST_CHECK(LntVmmDecodeSvmExit(SVM_EXIT_HLT) == LNTVMM_EXIT_HALT);
    HOST_CHECK(LntVmmDecodeVmxExit(VMX_EXIT_CPUID) == LNTVMM_EXIT_CPUID);
    HOST_CHECK(LntVmmDecodeVmxExit(VMX_EXIT_EPT_VIOLATION) == LNTVMM_EXIT_MEMORY);
    HOST_CHECK(LntVmmDecodeVmxExit(VMX_EXIT_WRMSR) == LNTVMM_EXIT_MSR);

    HOST_CHECK(LntVmmDeleteVcpu(&Part, 0) == 1);
    return HOST_CHECK_DONE();
}
