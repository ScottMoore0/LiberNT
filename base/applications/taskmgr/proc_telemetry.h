/*
 * PROJECT:     LiberNT Task Manager (taskmgr.exe)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Per-process GPU, Disk, and Network delta-rate telemetry aggregator
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef LIBERNT_TASKMGR_PROC_TELEMETRY_H
#define LIBERNT_TASKMGR_PROC_TELEMETRY_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TM_TELEMETRY_MAX_PROCS  256U

#define TM_METRIC_GPU           1U
#define TM_METRIC_DISK          2U
#define TM_METRIC_NET           3U

typedef struct _TM_PROC_RAW_SAMPLE
{
    uint32_t Pid;
    uint64_t CreateTime100ns;
    uint64_t DiskReadBytes;
    uint64_t DiskWriteBytes;
    uint64_t NetRecvBytes;
    uint64_t NetSendBytes;
    uint64_t GpuEngineTime100ns;
    uint64_t GpuDedicatedBytes;
} TM_PROC_RAW_SAMPLE;

typedef struct _TM_PROC_RATES
{
    uint32_t Pid;
    uint32_t GpuPermille;       /* 0..1000 (0.0% .. 100.0%) */
    uint64_t DiskBytesPerSec;
    uint64_t NetBytesPerSec;
    uint64_t GpuDedicatedBytes;
} TM_PROC_RATES;

typedef struct _TM_PROC_TELEMETRY_SLOT
{
    uint32_t InUse;
    uint32_t Generation;
    TM_PROC_RAW_SAMPLE Prev;
    uint64_t PrevTimestamp100ns;
    TM_PROC_RATES Rates;
} TM_PROC_TELEMETRY_SLOT;

typedef struct _TM_PROC_TELEMETRY_TABLE
{
    uint32_t ActiveCount;
    uint32_t CurrentGeneration;
    TM_PROC_TELEMETRY_SLOT Slots[TM_TELEMETRY_MAX_PROCS];
} TM_PROC_TELEMETRY_TABLE;

void TmTelemetryInit(TM_PROC_TELEMETRY_TABLE *Table);
void TmTelemetryBeginPass(TM_PROC_TELEMETRY_TABLE *Table);
int TmTelemetryUpdateProcess(TM_PROC_TELEMETRY_TABLE *Table,
                             const TM_PROC_RAW_SAMPLE *Sample,
                             uint64_t Timestamp100ns,
                             TM_PROC_RATES *RatesOut);
uint32_t TmTelemetrySweepStale(TM_PROC_TELEMETRY_TABLE *Table);
uint32_t TmTelemetryTopConsumers(const TM_PROC_TELEMETRY_TABLE *Table,
                                 uint32_t MetricKind,
                                 TM_PROC_RATES *OutList,
                                 uint32_t MaxOut);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_TASKMGR_PROC_TELEMETRY_H */
