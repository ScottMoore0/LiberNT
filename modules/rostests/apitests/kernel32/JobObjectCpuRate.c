/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test JobObjectCpuRateControlInformation query and set semantics
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

START_TEST(JobObjectCpuRate)
{
    HANDLE Job;
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION Info;
    DWORD RetLen;
    BOOL Ok;

    Job = CreateJobObjectW(NULL, NULL);
    ok(Job != NULL, "CreateJobObjectW failed: %lu\n", GetLastError());
    if (!Job)
        return;

    /* Default state on a fresh job is disabled (all zeros) */
    memset(&Info, 0xAA, sizeof(Info));
    RetLen = 0;
    Ok = QueryInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info), &RetLen);
    ok(Ok, "Initial QueryInformationJobObject failed: %lu\n", GetLastError());
    ok_dec(RetLen, (DWORD)sizeof(Info));
    ok_hex(Info.ControlFlags, 0);
    ok_hex(Info.CpuRate, 0);

    /* Invalid lengths and flag combinations */
    Info.ControlFlags = JOB_OBJECT_CPU_RATE_CONTROL_ENABLE | JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    Info.CpuRate = 5000;
    SetLastError(0xdeadbeef);
    Ok = SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, 4);
    ok(!Ok, "4-byte set unexpectedly succeeded\n");
    ok_dec(GetLastError(), ERROR_BAD_LENGTH);

    Info.ControlFlags = JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    Info.CpuRate = 5000;
    SetLastError(0xdeadbeef);
    Ok = SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info));
    ok(!Ok, "HARD_CAP without ENABLE unexpectedly succeeded\n");
    ok_dec(GetLastError(), ERROR_INVALID_PARAMETER);

    /* Hard cap bounds: 0 and 10001 fail, 1 and 10000 succeed */
    Info.ControlFlags = JOB_OBJECT_CPU_RATE_CONTROL_ENABLE | JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    Info.CpuRate = 0;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "CpuRate=0 succeeded\n");
    Info.CpuRate = 10001;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "CpuRate=10001 succeeded\n");
    Info.CpuRate = 1;
    ok(SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "CpuRate=1 failed: %lu\n", GetLastError());
    Info.CpuRate = 10000;
    ok(SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "CpuRate=10000 failed: %lu\n", GetLastError());

    memset(&Info, 0, sizeof(Info));
    ok(QueryInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info), &RetLen),
       "Query after HARD_CAP failed: %lu\n", GetLastError());
    ok_hex(Info.ControlFlags, JOB_OBJECT_CPU_RATE_CONTROL_ENABLE | JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP);
    ok_dec(Info.CpuRate, 10000);

    /* Weight-based bounds: 0 and 10 fail, 1..9 succeed */
    Info.ControlFlags = JOB_OBJECT_CPU_RATE_CONTROL_ENABLE | JOB_OBJECT_CPU_RATE_CONTROL_WEIGHT_BASED;
    Info.Weight = 0;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "Weight=0 succeeded\n");
    Info.Weight = 10;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "Weight=10 succeeded\n");
    Info.Weight = 5;
    ok(SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "Weight=5 failed: %lu\n", GetLastError());

    /* Min/Max rate bounds: min>=1, max<=10000, min<=max; exclusive with HARD_CAP */
    Info.ControlFlags = JOB_OBJECT_CPU_RATE_CONTROL_ENABLE | JOB_OBJECT_CPU_RATE_CONTROL_MIN_MAX_RATE;
    Info.MinRate = 0;
    Info.MaxRate = 10000;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "MinRate=0 succeeded\n");
    Info.MinRate = 6000;
    Info.MaxRate = 5000;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "MinRate>MaxRate succeeded\n");
    Info.MinRate = 1000;
    Info.MaxRate = 5000;
    ok(SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "MinRate=1000 MaxRate=5000 failed: %lu\n", GetLastError());

    Info.ControlFlags |= JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    ok(!SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "MIN_MAX_RATE|HARD_CAP succeeded\n");

    /* Clear (disable) resets flags and value to 0 */
    Info.ControlFlags = 0;
    Info.CpuRate = 999;
    ok(SetInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info)),
       "Disable failed: %lu\n", GetLastError());

    memset(&Info, 0xAA, sizeof(Info));
    ok(QueryInformationJobObject(Job, JobObjectCpuRateControlInformation, &Info, sizeof(Info), &RetLen),
       "Query after disable failed: %lu\n", GetLastError());
    ok_hex(Info.ControlFlags, 0);
    ok_hex(Info.CpuRate, 0);

    CloseHandle(Job);
}
