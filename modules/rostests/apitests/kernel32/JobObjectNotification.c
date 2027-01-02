/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test JobObjectNotificationLimitInformation and JobObjectLimitViolationInformation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

START_TEST(JobObjectNotification)
{
    HANDLE Job;
    JOBOBJECT_NOTIFICATION_LIMIT_INFORMATION Info;
    JOBOBJECT_LIMIT_VIOLATION_INFORMATION Viol;
    DWORD RetLen;
    BOOL Ok;

    Job = CreateJobObjectW(NULL, NULL);
    ok(Job != NULL, "CreateJobObjectW failed: %lu\n", GetLastError());
    if (!Job)
        return;

    /* Initial queries return zeros */
    memset(&Info, 0xAA, sizeof(Info));
    RetLen = 0;
    Ok = QueryInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info), &RetLen);
    ok(Ok, "Initial notification query failed: %lu\n", GetLastError());
    ok_dec(RetLen, (DWORD)sizeof(Info));
    ok_hex(Info.LimitFlags, 0);

    memset(&Viol, 0xAA, sizeof(Viol));
    RetLen = 0;
    Ok = QueryInformationJobObject(Job, JobObjectLimitViolationInformation, &Viol, sizeof(Viol), &RetLen);
    ok(Ok, "Initial violation query failed: %lu\n", GetLastError());
    ok_dec(RetLen, (DWORD)sizeof(Viol));
    ok_hex(Viol.LimitFlags, 0);
    ok_hex(Viol.ViolationLimitFlags, 0);

    /* Invalid flags rejected */
    memset(&Info, 0, sizeof(Info));
    Info.LimitFlags = JOB_OBJECT_LIMIT_WORKINGSET;
    SetLastError(0xdeadbeef);
    ok(!SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "WORKINGSET flag unexpectedly accepted\n");
    ok_dec(GetLastError(), ERROR_INVALID_PARAMETER);

    /* Rate control tolerance validation */
    memset(&Info, 0, sizeof(Info));
    Info.LimitFlags = JOB_OBJECT_LIMIT_RATE_CONTROL;
    Info.RateControlTolerance = (JOBOBJECT_RATE_CONTROL_TOLERANCE)0;
    Info.RateControlToleranceInterval = ToleranceIntervalShort;
    ok(!SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "Tolerance=0 unexpectedly accepted\n");

    Info.RateControlTolerance = ToleranceLow;
    Info.RateControlToleranceInterval = (JOBOBJECT_RATE_CONTROL_TOLERANCE_INTERVAL)0;
    ok(!SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "Interval=0 unexpectedly accepted\n");

    Info.RateControlToleranceInterval = ToleranceIntervalShort;
    ok(SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "Valid rate control notification failed: %lu\n", GetLastError());

    /* Memory + IO read notification limits persist */
    memset(&Info, 0, sizeof(Info));
    Info.LimitFlags = JOB_OBJECT_LIMIT_JOB_MEMORY | JOB_OBJECT_LIMIT_JOB_READ_BYTES;
    Info.JobMemoryLimit = 64ULL * 1024 * 1024;
    Info.IoReadBytesLimit = 1024 * 1024;
    ok(SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "Setting memory+read notification limits failed: %lu\n", GetLastError());

    memset(&Info, 0, sizeof(Info));
    ok(QueryInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info), &RetLen),
       "Query memory+read failed: %lu\n", GetLastError());
    ok_hex(Info.LimitFlags, JOB_OBJECT_LIMIT_JOB_MEMORY | JOB_OBJECT_LIMIT_JOB_READ_BYTES);
    ok(Info.JobMemoryLimit == 64ULL * 1024 * 1024, "JobMemoryLimit=%I64u\n", Info.JobMemoryLimit);
    ok(Info.IoReadBytesLimit == 1024 * 1024, "IoReadBytesLimit=%I64u\n", Info.IoReadBytesLimit);

    /* Clear with LimitFlags == 0 */
    memset(&Info, 0, sizeof(Info));
    ok(SetInformationJobObject(Job, JobObjectNotificationLimitInformation, &Info, sizeof(Info)),
       "Clear notification limits failed: %lu\n", GetLastError());

    CloseHandle(Job);
}
