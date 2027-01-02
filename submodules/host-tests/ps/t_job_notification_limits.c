/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify JobObjectNotificationLimitInformation and JobObjectLimitViolationInformation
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
    if (!HandleValid || Handle != (HANDLE)(ULONG_PTR)0x2345)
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

int main(void)
{
    HANDLE H = (HANDLE)(ULONG_PTR)0x2345;
    PSP_JOBOBJECT_NOTIFICATION_LIMIT_INFORMATION Info;
    PSP_JOBOBJECT_LIMIT_VIOLATION_INFORMATION Viol;
    ULONG RetLen = 0;
    NTSTATUS Status;

    InitTestJob();

    /* Initial queries return zeros and exact ABI sizes (48 and 80 bytes) */
    memset(&Info, 0xAA, sizeof(Info));
    Status = NtQueryInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info), &RetLen);
    HOST_CHECK(Status == STATUS_SUCCESS);
    HOST_CHECK(RetLen == 48);
    HOST_CHECK(Info.LimitFlags == 0 && Info.JobMemoryLimit == 0);

    memset(&Viol, 0xAA, sizeof(Viol));
    Status = NtQueryInformationJobObject(H, JobObjectLimitViolationInformation, &Viol, sizeof(Viol), &RetLen);
    HOST_CHECK(Status == STATUS_SUCCESS);
    HOST_CHECK(RetLen == 80);
    HOST_CHECK(Viol.LimitFlags == 0 && Viol.ViolationLimitFlags == 0);

    /* Short query buffers rejected */
    HOST_CHECK(NtQueryInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, 32, &RetLen) ==
               STATUS_INFO_LENGTH_MISMATCH);
    HOST_CHECK(RetLen == 48);
    HOST_CHECK(NtQueryInformationJobObject(H, JobObjectLimitViolationInformation, &Viol, 64, &RetLen) ==
               STATUS_INFO_LENGTH_MISMATCH);
    HOST_CHECK(RetLen == 80);

    /* LimitViolationInformation is read-only */
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectLimitViolationInformation, &Viol, sizeof(Viol)) ==
               STATUS_INVALID_INFO_CLASS);

    /* Bad set lengths */
    memset(&Info, 0, sizeof(Info));
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, 40) ==
               STATUS_INFO_LENGTH_MISMATCH);

    /* Invalid LimitFlags rejected (WorkingSet 0x1, ProcessMemory 0x100, JobMemoryLow 0x80000) */
    Info.LimitFlags = 0x00000001UL;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    Info.LimitFlags = 0x00000100UL;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);
    Info.LimitFlags = 0x00080000UL;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    /* RateControl tolerance and interval validation (1..3 valid, 0 and 4 invalid) */
    memset(&Info, 0, sizeof(Info));
    Info.LimitFlags = PSP_JOB_LIMIT_RATE_CONTROL;
    Info.RateControlTolerance = 0;
    Info.RateControlToleranceInterval = PSP_JOB_TOLERANCE_INTERVAL_SHORT;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    Info.RateControlTolerance = 4;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    Info.RateControlTolerance = PSP_JOB_TOLERANCE_LOW;
    Info.RateControlToleranceInterval = 0;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    Info.RateControlToleranceInterval = 4;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_INVALID_PARAMETER);

    /* OOM leaves job unmodified */
    Info.RateControlTolerance = PSP_JOB_TOLERANCE_HIGH;
    Info.RateControlToleranceInterval = PSP_JOB_TOLERANCE_INTERVAL_LONG;
    HostPoolFailAfter = 0;
    Status = NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info));
    HostPoolFailAfter = -1;
    HOST_CHECK(Status == STATUS_INSUFFICIENT_RESOURCES);
    HOST_CHECK(TestJob.NotificationInfo == NULL && TestJob.EffectiveNotificationLimitCount == 0);

    /* Valid RateControl + Memory + Read/Write/Time limits stored cleanly */
    Info.LimitFlags = PSP_JOB_LIMIT_JOB_MEMORY | PSP_JOB_LIMIT_JOB_READ_BYTES |
                      PSP_JOB_LIMIT_JOB_WRITE_BYTES | PSP_JOB_LIMIT_JOB_TIME |
                      PSP_JOB_LIMIT_RATE_CONTROL;
    Info.JobMemoryLimit = 64ULL * 1024 * 1024;
    Info.IoReadBytesLimit = 1024 * 1024;
    Info.IoWriteBytesLimit = 2048 * 1024;
    Info.PerJobUserTimeLimit.QuadPart = 5000000LL;
    Info.RateControlTolerance = PSP_JOB_TOLERANCE_LOW;
    Info.RateControlToleranceInterval = PSP_JOB_TOLERANCE_INTERVAL_SHORT;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(TestJob.EffectiveNotificationLimitCount == 1);

    memset(&Info, 0, sizeof(Info));
    HOST_CHECK(NtQueryInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info), &RetLen) ==
               STATUS_SUCCESS);
    HOST_CHECK(Info.LimitFlags == PSP_JOB_NOTIFICATION_LIMIT_VALID_FLAGS);
    HOST_CHECK(Info.JobMemoryLimit == 64ULL * 1024 * 1024);
    HOST_CHECK(Info.IoReadBytesLimit == 1024 * 1024);
    HOST_CHECK(Info.IoWriteBytesLimit == 2048 * 1024);
    HOST_CHECK(Info.PerJobUserTimeLimit.QuadPart == 5000000LL);
    HOST_CHECK(Info.RateControlTolerance == PSP_JOB_TOLERANCE_LOW);
    HOST_CHECK(Info.RateControlToleranceInterval == PSP_JOB_TOLERANCE_INTERVAL_SHORT);

    /* Violation query reflects live counters against configured thresholds */
    TestJob.ReadTransferCount = 1024 * 1024;
    TestJob.WriteTransferCount = 100;
    TestJob.TotalUserTime.QuadPart = 6000000LL;
    TestJob.CurrentJobMemoryUsed = (64ULL * 1024 * 1024) >> PAGE_SHIFT;
    HOST_CHECK(NtQueryInformationJobObject(H, JobObjectLimitViolationInformation, &Viol, sizeof(Viol), &RetLen) ==
               STATUS_SUCCESS);
    HOST_CHECK(Viol.LimitFlags == PSP_JOB_NOTIFICATION_LIMIT_VALID_FLAGS);
    HOST_CHECK(Viol.ViolationLimitFlags ==
               (PSP_JOB_LIMIT_JOB_READ_BYTES | PSP_JOB_LIMIT_JOB_TIME | PSP_JOB_LIMIT_JOB_MEMORY));
    HOST_CHECK(Viol.IoReadBytes == 1024 * 1024 && Viol.IoWriteBytes == 100);
    HOST_CHECK(Viol.JobMemory == 64ULL * 1024 * 1024);

    /* Updating with subset clears disabled fields */
    memset(&Info, 0, sizeof(Info));
    Info.LimitFlags = PSP_JOB_LIMIT_JOB_MEMORY;
    Info.JobMemoryLimit = 32ULL * 1024 * 1024;
    Info.IoReadBytesLimit = 99999; /* disabled: must not be stored */
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_SUCCESS);
    memset(&Info, 0xAA, sizeof(Info));
    HOST_CHECK(NtQueryInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info), &RetLen) ==
               STATUS_SUCCESS);
    HOST_CHECK(Info.LimitFlags == PSP_JOB_LIMIT_JOB_MEMORY);
    HOST_CHECK(Info.JobMemoryLimit == 32ULL * 1024 * 1024 && Info.IoReadBytesLimit == 0);

    /* Clear via LimitFlags == 0 frees NotificationInfo */
    memset(&Info, 0, sizeof(Info));
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(TestJob.NotificationInfo == NULL && TestJob.EffectiveNotificationLimitCount == 0);

    /* Re-enable and verify PspDeleteJob frees NotificationInfo without ASan leak */
    Info.LimitFlags = PSP_JOB_LIMIT_JOB_READ_BYTES;
    Info.IoReadBytesLimit = 4096;
    HOST_CHECK(NtSetInformationJobObject(H, JobObjectNotificationLimitInformation, &Info, sizeof(Info)) ==
               STATUS_SUCCESS);
    HOST_CHECK(TestJob.NotificationInfo != NULL);
    CleanupTestJob();
    HOST_CHECK(TestJob.NotificationInfo == NULL);

    return HOST_CHECK_DONE();
}
