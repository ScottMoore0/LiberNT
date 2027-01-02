/*
 * PROJECT:     LiberNT Host-Side Tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Deterministic ASan/UBSan corpus fuzzer for NTOS PS Job Object
 *              Set/Query information paths (CPU rate, notification limits, OOM)
 * COPYRIGHT:   Copyright 2026 LiberNT Contributors
 */

#include "ntos/ps/psjob.c"
#include <hostrt.h>

VOID NTAPI PspRundownPropertySet(PPS_PROPERTY_SET Set) { UNREFERENCED_PARAMETER(Set); }

static EJOB FuzzJob;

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
    UNREFERENCED_PARAMETER(DesiredAccess);
    UNREFERENCED_PARAMETER(ObjectType);
    UNREFERENCED_PARAMETER(AccessMode);
    UNREFERENCED_PARAMETER(HandleInformation);
    if (Handle != (HANDLE)(ULONG_PTR)0x7777)
        return STATUS_INVALID_HANDLE;
    *Object = &FuzzJob;
    return STATUS_SUCCESS;
}

static ULONG FuzzState = 0x20260420u;
static ULONG FuzzNext(void)
{
    ULONG x = FuzzState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    FuzzState = x;
    return x;
}

int main(void)
{
    HANDLE H = (HANDLE)(ULONG_PTR)0x7777;
    UCHAR Buf[128];
    ULONG Iter;
    ULONG RetLen;

    RtlZeroMemory(&FuzzJob, sizeof(FuzzJob));
    InitializeListHead(&FuzzJob.ProcessListHead);
    InitializeListHead(&FuzzJob.ChildJobListHead);
    ExInitializeResourceLite(&FuzzJob.JobLock);
    ExInitializeResourceLite(&PspJobListLock);
    InitializeListHead(&PspJobList);

    /* Fuzz 2,000 deterministic Set/Query requests across job info classes, lengths, payloads, and OOM */
    for (Iter = 0; Iter < 2000; ++Iter)
    {
        static const JOBOBJECTINFOCLASS Classes[] = {
            JobObjectBasicUIRestrictions,
            JobObjectEndOfJobTimeInformation,
            JobObjectNotificationLimitInformation,
            JobObjectLimitViolationInformation,
            JobObjectCpuRateControlInformation,
            JobObjectSecurityLimitInformation,
            (JOBOBJECTINFOCLASS)0,
            (JOBOBJECTINFOCLASS)99,
        };
        JOBOBJECTINFOCLASS Cls = Classes[FuzzNext() % ARRAYSIZE(Classes)];
        ULONG Len;
        ULONG i;
        NTSTATUS Status;

        for (i = 0; i < sizeof(Buf); i += 4)
        {
            ULONG v = FuzzNext();
            memcpy(&Buf[i], &v, 4);
        }

        switch (FuzzNext() % 6)
        {
            case 0: Len = 0; break;
            case 1: Len = 4; break;
            case 2: Len = 8; break;
            case 3: Len = 48; break;
            case 4: Len = 80; break;
            default: Len = FuzzNext() % sizeof(Buf); break;
        }

        /* Bias half of CPU rate payloads toward structured flag masks with boundary rates */
        if (Cls == JobObjectCpuRateControlInformation && (FuzzNext() & 1))
        {
            PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION *Cpu =
                (PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION *)Buf;
            static const ULONG FlagSeeds[] = {
                0,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_NOTIFY,
                PSP_JOB_CPU_RATE_CONTROL_ENABLE | PSP_JOB_CPU_RATE_CONTROL_HARD_CAP |
                    PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED,
                0xFFFFFFFFu,
            };
            static const USHORT RateSeeds[] = { 0, 1, 9, 10, 5000, 10000, 10001, 65535 };
            Cpu->ControlFlags = FlagSeeds[FuzzNext() % ARRAYSIZE(FlagSeeds)];
            if (Cpu->ControlFlags & PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE)
            {
                Cpu->MinRate = RateSeeds[FuzzNext() % ARRAYSIZE(RateSeeds)];
                Cpu->MaxRate = RateSeeds[FuzzNext() % ARRAYSIZE(RateSeeds)];
            }
            else
            {
                Cpu->CpuRate = RateSeeds[FuzzNext() % ARRAYSIZE(RateSeeds)];
            }
            Len = sizeof(*Cpu);
        }

        /* Inject periodic pool failures to fuzz OOM rollback paths */
        HostPoolFailAfter = (Iter % 29 == 0) ? 0 : -1;

        if (FuzzNext() & 1)
        {
            Status = NtSetInformationJobObject(H, Cls, Buf, Len);
            if (Cls == JobObjectLimitViolationInformation || Cls == (JOBOBJECTINFOCLASS)0 ||
                Cls == (JOBOBJECTINFOCLASS)99)
            {
                HOST_CHECK(Status == STATUS_INVALID_INFO_CLASS);
            }
            if (Cls == JobObjectCpuRateControlInformation && Len == 8 && NT_SUCCESS(Status))
            {
                PSP_JOBOBJECT_CPU_RATE_CONTROL_INFORMATION Q;
                HOST_CHECK(NtQueryInformationJobObject(H, Cls, &Q, sizeof(Q), &RetLen) == STATUS_SUCCESS);
                HOST_CHECK(RetLen == 8);
                if (Q.ControlFlags & PSP_JOB_CPU_RATE_CONTROL_MIN_MAX_RATE)
                {
                    HOST_CHECK(Q.MinRate >= 1 && Q.MaxRate <= 10000 && Q.MinRate <= Q.MaxRate);
                }
                else if (Q.ControlFlags & PSP_JOB_CPU_RATE_CONTROL_WEIGHT_BASED)
                {
                    HOST_CHECK(Q.Weight >= 1 && Q.Weight <= 9);
                }
                else if (Q.ControlFlags & PSP_JOB_CPU_RATE_CONTROL_ENABLE)
                {
                    HOST_CHECK(Q.CpuRate >= 1 && Q.CpuRate <= 10000);
                }
            }
        }
        else
        {
            RetLen = 0xdeadbeef;
            Status = NtQueryInformationJobObject(H, Cls, Buf, Len, &RetLen);
            if (Cls == JobObjectCpuRateControlInformation && Len >= 8)
                HOST_CHECK(Status == STATUS_SUCCESS && RetLen == 8);
            else if (Cls == JobObjectNotificationLimitInformation && Len >= 48)
                HOST_CHECK(Status == STATUS_SUCCESS && RetLen == 48);
            else if (Cls == JobObjectLimitViolationInformation && Len >= 80)
                HOST_CHECK(Status == STATUS_SUCCESS && RetLen == 80);
        }
        HostPoolFailAfter = -1;
    }

    /* Clean teardown verifies zero pool leaks under ASan */
    PspDeleteJob(&FuzzJob);
    ExDeleteResourceLite(&PspJobListLock);
    HOST_CHECK(FuzzJob.CpuRateControl == NULL && FuzzJob.NotificationInfo == NULL);

    return HOST_CHECK_DONE();
}
