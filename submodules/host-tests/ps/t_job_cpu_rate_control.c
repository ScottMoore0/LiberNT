/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify JobObjectCpuRateControlInformation validation, storage, OOM rollback, and cleanup
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "ntos/ps/psjob.c"
#include <hostrt.h>

static EJOB TestJob;
static BOOLEAN HandleValid;

NTSTATUS
NTAPI
ObReferenceObjectByHandle(
    _In_ HANDLE Handle,
    _In_ ACCESS_MASK DesiredAccess,
    _In_opt_ POBJECT_TYPE ObjectType,
    _In_ KPROCESSOR_MODE AccessMode,
    _Out_ PVOID *Object,
    _Out_opt_ POBJECT_HANDLE_INFORMATION HandleInformation)
{
    (void)DesiredAccess;
    (void)ObjectType;
    (void)AccessMode;
    (void)HandleInformation;
    if (!HandleValid || Handle != (HANDLE)(ULONG_PTR)0x1234)
        return STATUS_INVALID_HANDLE;
    *Object = &TestJob;
    return STATUS_SUCCESS;
}

VOID
NTAPI
PspRundownPropertySet(_Inout_ PPS_PROPERTY_SET PropertySet)
{
    (void)PropertySet;
}

static VOID
InitTestJob(VOID)
{
    RtlZeroMemory(&TestJob, sizeof(TestJob));
    InitializeListHead(&TestJob.ProcessListHead);
    InitializeListHead(&TestJob.ChildJobListHead);
    ExInitializeResourceLite(&TestJob.JobLock);
    ExInitializeResourceLite(&PspJobListLock);
    InitializeListHead(&PspJobList);
    HandleValid = TRUE;
}

static VOID
CleanupTestJob(VOID)
{
    HandleValid = FALSE;
    PspDeleteJob(&TestJob);
    ExDeleteResourceLite(&PspJobListLock);
}

static NTSTATUS
SetRate(ULONG Flags, ULONG Value, ULONG Size)
{
    PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION Info;
    Info.ControlFlags = Flags;
    Info.CpuRate = Value;
    return NtSetInformationJobObject((HANDLE)(ULONG_PTR)0x1234,
                                     JobObjectCpuRateControlInformation,
                                     &Info,
                                     Size);
}

static NTSTATUS
QueryRate(PPSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION Info, ULONG Size, PULONG RetLen)
{
    return NtQueryInformationJobObject((HANDLE)(ULONG_PTR)0x1234,
                                       JobObjectCpuRateControlInformation,
                                       Info,
                                       Size,
                                       RetLen);
}

int main(void)
{
    PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION Info;
    ULONG RetLen = 0;
    NTSTATUS Status;

    InitTestJob();

    /* Initial query returns zeros and 8-byte ReturnLength */
    memset(&Info, 0xAA, sizeof(Info));
    Status = QueryRate(&Info, sizeof(Info), &RetLen);
    HOST_CHECK(Status == STATUS_SUCCESS);
    HOST_CHECK(RetLen == sizeof(Info));
    HOST_CHECK(Info.ControlFlags == 0);
    HOST_CHECK(Info.CpuRate == 0);

    /* Short query buffer fails with STATUS_INFO_LENGTH_MISMATCH */
    Status = QueryRate(&Info, 4, &RetLen);
    HOST_CHECK(Status == STATUS_INFO_LENGTH_MISMATCH);
    HOST_CHECK(RetLen == sizeof(Info));

    /* Alignment helper returns 4-byte alignment */
    HOST_CHECK(PspJobInformationAlignment(JobObjectCpuRateControlInformation) ==
               TYPE_ALIGNMENT(PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION));

    /* Bad set sizes */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 5000, 4) ==
               STATUS_INFO_LENGTH_MISMATCH);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 5000, 12) ==
               STATUS_INFO_LENGTH_MISMATCH);

    /* Invalid flag bits and flags without ENABLE */
    HOST_CHECK(SetRate(0x41, 5000, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 5000, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 5, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE, (5000UL << 16) | 1000UL, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    /* OOM on first enable leaves job clean */
    HostPoolFailAfter = 0;
    Status = SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 5000, sizeof(Info));
    HostPoolFailAfter = -1;
    HOST_CHECK(Status == STATUS_INSUFFICIENT_RESOURCES);
    HOST_CHECK(TestJob.CpuRateControl == NULL);
    HOST_CHECK(TestJob.CpuRateControlActive == 0);
    HOST_CHECK(TestJob.OwnCpuRateControl == 0);

    /* ENABLE only: rate 0 invalid, 1..10000 valid, 10001 invalid */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE, 0, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE, 10001, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE, 5000, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(TestJob.CpuRateControlActive == 1 && TestJob.OwnCpuRateControl == 1);
    HOST_CHECK(QueryRate(&Info, sizeof(Info), &RetLen) == STATUS_SUCCESS);
    HOST_CHECK(Info.ControlFlags == PSP_JOB_CPU_RATE_CONTROL_ENABLE && Info.CpuRate == 5000);

    /* HARD_CAP boundaries: 0 invalid, 1 valid, 10000 valid, 10001 invalid */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 0, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 1, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 10000, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 10001, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(QueryRate(&Info, sizeof(Info), &RetLen) == STATUS_SUCCESS);
    HOST_CHECK(Info.ControlFlags == (PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP));
    HOST_CHECK(Info.CpuRate == 10000);

    /* WEIGHT_BASED boundaries: 0 invalid, 1..9 valid, 10 invalid; HARD_CAP|WEIGHT_BASED allowed on Win11 */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 0, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 1, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 9, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 10, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP |
                       PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, 5, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(QueryRate(&Info, sizeof(Info), &RetLen) == STATUS_SUCCESS);
    HOST_CHECK(Info.ControlFlags == 0x7 && Info.Weight == 5);

    /* MIN_MAX_RATE boundaries: min>=1, max<=10000, min<=max, exclusive with HARD_CAP/WEIGHT_BASED */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                       (10000UL << 16) | 0UL, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                       (5000UL << 16) | 6000UL, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                       (10001UL << 16) | 1UL, sizeof(Info)) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE |
                       PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, (5000UL << 16) | 1000UL, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE |
                       PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED, (5000UL << 16) | 1000UL, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                       (10000UL << 16) | 1UL, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                       (5000UL << 16) | 5000UL, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(QueryRate(&Info, sizeof(Info), &RetLen) == STATUS_SUCCESS);
    HOST_CHECK(Info.ControlFlags == (PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE));
    HOST_CHECK(Info.MinRate == 5000);
    HOST_CHECK(Info.MaxRate == 5000);

    /* NOTIFY combinations */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_NOTIFY,
                       5000, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_NOTIFY |
                       PSP_JOB_CPU_RATE_CONTROL_HARD_CAP, 2500, sizeof(Info)) == STATUS_SUCCESS);

    /* Disable clears control and frees pool entry */
    HOST_CHECK(SetRate(0, 1234, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(TestJob.CpuRateControl == NULL);
    HOST_CHECK(TestJob.CpuRateControlActive == 0 && TestJob.OwnCpuRateControl == 0);
    HOST_CHECK(QueryRate(&Info, sizeof(Info), &RetLen) == STATUS_SUCCESS);
    HOST_CHECK(Info.ControlFlags == 0 && Info.CpuRate == 0);

    /* Re-enable and verify PspDeleteJob frees CpuRateControl without ASan leak */
    HOST_CHECK(SetRate(PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP,
                       7500, sizeof(Info)) == STATUS_SUCCESS);
    HOST_CHECK(TestJob.CpuRateControl != NULL);
    CleanupTestJob();
    HOST_CHECK(TestJob.CpuRateControl == NULL);

    return HOST_CHECK_DONE();
}
