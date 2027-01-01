/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Architecture-neutral fallback backend for non-amd64 targets
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include <libernt/drivers/lntvmm.h>

uint32_t LntVmmDecodeSvmExit(uint64_t SvmExitCode)
{
    (void)SvmExitCode;
    return LNTVMM_EXIT_EXCEPTION;
}

uint32_t LntVmmDecodeVmxExit(uint32_t VmxExitReason)
{
    (void)VmxExitReason;
    return LNTVMM_EXIT_EXCEPTION;
}

void LntVmmArchQueryCapability(LNTVMM_CAPABILITY *Cap)
{
    memset(Cap, 0, sizeof(*Cap));
    Cap->Version = 1;
    Cap->MaxPartitions = LNTVMM_MAX_PARTITIONS;
    Cap->MaxVcpusPerPartition = LNTVMM_MAX_VCPUS;
}

int LntVmmArchRunVcpu(LNTVMM_PARTITION *Part, LNTVMM_VCPU *Vcpu, LNTVMM_EXIT_CONTEXT *ExitOut)
{
    (void)Part;
    memset(ExitOut, 0, sizeof(*ExitOut));
    ExitOut->ExitReason = LNTVMM_EXIT_HALT;
    ExitOut->Rip = Vcpu->Regs.Rip;
    return 1;
}
