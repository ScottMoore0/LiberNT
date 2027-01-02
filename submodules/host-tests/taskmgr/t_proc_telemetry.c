/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Task Manager per-process GPU/Disk/Network delta-rate and PID-reuse telemetry tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "base/applications/taskmgr/proc_telemetry.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

int main(void)
{
    TM_PROC_TELEMETRY_TABLE Table;
    TM_PROC_RAW_SAMPLE S1, S2;
    TM_PROC_RATES R, Top[4];
    uint64_t T0 = 100000000ULL; /* 10.0s */
    uint64_t T1 = 110000000ULL; /* 11.0s (1.0s elapsed) */
    uint32_t Count;

    TmTelemetryInit(&Table);
    CHECK(Table.ActiveCount == 0U);
    CHECK(TmTelemetryUpdateProcess(NULL, &S1, T0, &R) == 0);

    /* Pass 1: baseline samples for PID 100 and PID 200 */
    TmTelemetryBeginPass(&Table);
    memset(&S1, 0, sizeof(S1));
    S1.Pid = 100U;
    S1.CreateTime100ns = 5000ULL;
    S1.DiskReadBytes = 1000ULL;
    S1.NetRecvBytes = 2000ULL;
    S1.GpuEngineTime100ns = 0ULL;
    S1.GpuDedicatedBytes = 64ULL * 1024ULL * 1024ULL;
    CHECK(TmTelemetryUpdateProcess(&Table, &S1, T0, &R) == 1);
    CHECK(R.DiskBytesPerSec == 0ULL && R.NetBytesPerSec == 0ULL && R.GpuPermille == 0U);

    memset(&S2, 0, sizeof(S2));
    S2.Pid = 200U;
    S2.CreateTime100ns = 6000ULL;
    S2.GpuDedicatedBytes = 256ULL * 1024ULL * 1024ULL;
    CHECK(TmTelemetryUpdateProcess(&Table, &S2, T0, &R) == 1);
    CHECK(Table.ActiveCount == 2U);

    /* Pass 2: 1.0s later -> verify exact Disk B/s, Net B/s, GPU permille */
    TmTelemetryBeginPass(&Table);
    S1.DiskReadBytes += 500000ULL;
    S1.DiskWriteBytes += 250000ULL; /* 750,000 B/s */
    S1.NetSendBytes += 120000ULL;   /* 120,000 B/s */
    S1.GpuEngineTime100ns += 2500000ULL; /* 25.0% -> 250 permille */
    CHECK(TmTelemetryUpdateProcess(&Table, &S1, T1, &R) == 1);
    CHECK(R.DiskBytesPerSec == 750000ULL);
    CHECK(R.NetBytesPerSec == 120000ULL);
    CHECK(R.GpuPermille == 250U);

    S2.DiskWriteBytes += 100000ULL;
    S2.NetRecvBytes += 900000ULL;
    S2.GpuEngineTime100ns += 15000000ULL; /* >100% clamps to 1000 permille */
    CHECK(TmTelemetryUpdateProcess(&Table, &S2, T1, &R) == 1);
    CHECK(R.GpuPermille == 1000U && R.NetBytesPerSec == 900000ULL);

    /* Top consumers ranking */
    Count = TmTelemetryTopConsumers(&Table, TM_METRIC_GPU, Top, 4U);
    CHECK(Count == 2U && Top[0].Pid == 200U && Top[1].Pid == 100U);
    Count = TmTelemetryTopConsumers(&Table, TM_METRIC_DISK, Top, 4U);
    CHECK(Count == 2U && Top[0].Pid == 100U && Top[1].Pid == 200U);
    Count = TmTelemetryTopConsumers(&Table, TM_METRIC_NET, Top, 4U);
    CHECK(Count == 2U && Top[0].Pid == 200U && Top[1].Pid == 100U);

    /* PID reuse with different CreateTime resets rates cleanly instead of spiking */
    TmTelemetryBeginPass(&Table);
    S1.CreateTime100ns = 99999ULL;
    S1.DiskReadBytes = 99999999ULL;
    CHECK(TmTelemetryUpdateProcess(&Table, &S1, T1 + 10000000ULL, &R) == 1);
    CHECK(R.DiskBytesPerSec == 0ULL && R.GpuPermille == 0U);

    /* Stale PID 200 (not seen in pass 3) is swept cleanly */
    CHECK(TmTelemetrySweepStale(&Table) == 1U);
    CHECK(Table.ActiveCount == 1U);

    /* Counter regression does not underflow */
    TmTelemetryBeginPass(&Table);
    S1.DiskReadBytes = 10ULL; /* Regressed below 99999999 */
    CHECK(TmTelemetryUpdateProcess(&Table, &S1, T1 + 20000000ULL, &R) == 1);
    CHECK(R.DiskBytesPerSec == 0ULL);


    {
        TM_PROC_TELEMETRY_TABLE SatTab;
        TM_PROC_RAW_SAMPLE S0, S1;
        TM_PROC_RATES Out;

        TmTelemetryInit(&SatTab);
        memset(&S0, 0, sizeof(S0));
        S0.Pid = 777U;
        S0.CreateTime100ns = 9000ULL;
        TmTelemetryBeginPass(&SatTab);
        CHECK(TmTelemetryUpdateProcess(&SatTab, &S0, 10000000ULL, &Out) == 1);

        S1 = S0;
        S1.DiskReadBytes = UINT64_MAX - 10ULL;
        S1.DiskWriteBytes = 1000ULL;
        S1.NetRecvBytes = UINT64_MAX - 5ULL;
        S1.NetSendBytes = 500ULL;
        TmTelemetryBeginPass(&SatTab);
        CHECK(TmTelemetryUpdateProcess(&SatTab, &S1, 20000000ULL, &Out) == 1);
        CHECK(Out.DiskBytesPerSec == (UINT64_MAX / 10000000ULL) * 10000000ULL);
        CHECK(Out.NetBytesPerSec == (UINT64_MAX / 10000000ULL) * 10000000ULL);
    }

    if (Failures)
    {
        fprintf(stderr, "t_proc_telemetry: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
