/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify PspSetExtendedMitigationPolicy rejects clearing non-runtime flags and enforces Win32k lockdown
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "ntos/ps/psaccessors.c"
#include <hostrt.h>

static VOID
InitProcess(PEPROCESS Process)
{
    RtlZeroMemory(Process, sizeof(*Process));
}

int main(void)
{
    EPROCESS Proc;
    ULONG Flags;

    /* ProcessASLRPolicy: bottom-up (bit 0) active when StackRandomizationDisabled == 0, HighEntropy (bit 2) = MF1 bit 5 */
    InitProcess(&Proc);
    Proc.MitigationFlagsValues.StackRandomizationDisabled = 0;
    Proc.MitigationFlags |= (1UL << 5); /* HighEntropyASLREnabled */

    Flags = PsGetProcessMitigationPolicyFlags(&Proc, PSP_ASLR_POLICY);
    HOST_CHECK(Flags == 0x5);

    /* Clearing bottom-up or high-entropy must fail with STATUS_ACCESS_DENIED (Win11 24H2 parity) */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x0) == STATUS_ACCESS_DENIED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x4) == STATUS_ACCESS_DENIED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x1) == STATUS_ACCESS_DENIED);

    /* Re-asserting active non-runtime flags succeeds idempotently */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x5) == STATUS_SUCCESS);
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_ASLR_POLICY) == 0x5);

    /* Adding runtime ForceRelocateImages (0x2) while preserving 0x5 succeeds */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x7) == STATUS_SUCCESS);
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_ASLR_POLICY) == 0x7);

    /* Attempting to clear ForceRelocateImages fails with STATUS_ACCESS_DENIED */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x5) == STATUS_ACCESS_DENIED);

    /* Non-runtime bit (HighEntropy 0x4) is not turned on at runtime when initially off */
    InitProcess(&Proc);
    Proc.MitigationFlagsValues.StackRandomizationDisabled = 1;
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_ASLR_POLICY) == 0x0);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x4) == STATUS_SUCCESS);
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_ASLR_POLICY) == 0x0);

    /* Undefined high flag bit rejected */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_ASLR_POLICY, 0x10) == STATUS_INVALID_PARAMETER);

    /* SystemCallDisablePolicy: Win32k lockdown rejected once Win32Process is attached, allowed before */
    InitProcess(&Proc);
    Proc.Win32Process = (PVOID)(ULONG_PTR)0x1000;
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY, 0x1) == STATUS_TOO_LATE);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY, 0x2) == STATUS_TOO_LATE);
    /* DisallowFsctlSystemCalls (0x4) is still allowed when Win32Process != NULL */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY, 0x4) == STATUS_SUCCESS);
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY) == 0x4);

    InitProcess(&Proc);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY, 0x1) == STATUS_SUCCESS);
    HOST_CHECK(PsGetProcessMitigationPolicyFlags(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY) == 0x1);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SYSTEM_CALL_DISABLE_POLICY, 0x0) == STATUS_ACCESS_DENIED);

    /* ExtensionPointDisable, FontDisable, ImageLoad, DynamicCode one-way checks */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_EXTENSION_POINT_DISABLE_POLICY, 0x1) == STATUS_SUCCESS);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_EXTENSION_POINT_DISABLE_POLICY, 0x0) == STATUS_ACCESS_DENIED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_FONT_DISABLE_POLICY, 0x3) == STATUS_SUCCESS);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_FONT_DISABLE_POLICY, 0x1) == STATUS_ACCESS_DENIED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_IMAGE_LOAD_POLICY, 0x7) == STATUS_SUCCESS);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_IMAGE_LOAD_POLICY, 0x3) == STATUS_ACCESS_DENIED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_DYNAMIC_CODE_POLICY, 0x3) == STATUS_SUCCESS);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_DYNAMIC_CODE_POLICY, 0x1) == STATUS_ACCESS_DENIED);

    /* Policy boundary & unsupported checks */
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_DEP_POLICY, 0x1) == STATUS_NOT_SUPPORTED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_CONTROL_FLOW_GUARD_POLICY, 0x1) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_SIDE_CHANNEL_ISOLATION_POLICY, 0x10) == STATUS_NOT_SUPPORTED);
    HOST_CHECK(PspSetExtendedMitigationPolicy(&Proc, PSP_EXTENDED_POLICY_COUNT, 0x0) == STATUS_INVALID_PARAMETER);

    return HOST_CHECK_DONE();
}
