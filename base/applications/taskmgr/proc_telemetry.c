/*
 * PROJECT:     LiberNT Task Manager (taskmgr.exe)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Per-process GPU, Disk, and Network delta-rate telemetry aggregator
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "proc_telemetry.h"

#define TM_TICKS_PER_SEC        10000000ULL
#define TM_MIN_ELAPSED_100NS    100000ULL   /* 10 ms floor to prevent divide-by-near-zero spikes */

void TmTelemetryInit(TM_PROC_TELEMETRY_TABLE *Table)
{
    if (!Table)
        return;
    memset(Table, 0, sizeof(*Table));
}

void TmTelemetryBeginPass(TM_PROC_TELEMETRY_TABLE *Table)
{
    if (!Table)
        return;
    Table->CurrentGeneration++;
    if (Table->CurrentGeneration == 0U)
        Table->CurrentGeneration = 1U;
}

static uint64_t SafeDelta(uint64_t Now, uint64_t Prev)
{
    return (Now >= Prev) ? (Now - Prev) : 0ULL;
}

static uint64_t SaturatingAdd(uint64_t A, uint64_t B)
{
    return (A > UINT64_MAX - B) ? UINT64_MAX : (A + B);
}

static uint64_t ScaleBytesPerSec(uint64_t DeltaBytes, uint64_t Elapsed100ns)
{
    if (DeltaBytes == 0ULL || Elapsed100ns == 0ULL)
        return 0ULL;
    if (DeltaBytes <= (UINT64_MAX / TM_TICKS_PER_SEC))
        return (DeltaBytes * TM_TICKS_PER_SEC) / Elapsed100ns;
    return (DeltaBytes / Elapsed100ns) * TM_TICKS_PER_SEC;
}

int TmTelemetryUpdateProcess(TM_PROC_TELEMETRY_TABLE *Table,
                             const TM_PROC_RAW_SAMPLE *Sample,
                             uint64_t Timestamp100ns,
                             TM_PROC_RATES *RatesOut)
{
    uint32_t i;
    uint32_t FoundIdx = TM_TELEMETRY_MAX_PROCS;
    uint32_t FreeIdx = TM_TELEMETRY_MAX_PROCS;
    TM_PROC_TELEMETRY_SLOT *Slot;

    if (!Table || !Sample)
        return 0;

    for (i = 0; i < TM_TELEMETRY_MAX_PROCS; ++i)
    {
        if (Table->Slots[i].InUse)
        {
            if (Table->Slots[i].Prev.Pid == Sample->Pid)
            {
                FoundIdx = i;
                break;
            }
        }
        else if (FreeIdx == TM_TELEMETRY_MAX_PROCS)
        {
            FreeIdx = i;
        }
    }

    if (FoundIdx == TM_TELEMETRY_MAX_PROCS)
    {
        if (FreeIdx == TM_TELEMETRY_MAX_PROCS)
            return 0;
        Slot = &Table->Slots[FreeIdx];
        memset(Slot, 0, sizeof(*Slot));
        Slot->InUse = 1U;
        Slot->Generation = Table->CurrentGeneration;
        Slot->Prev = *Sample;
        Slot->PrevTimestamp100ns = Timestamp100ns;
        Slot->Rates.Pid = Sample->Pid;
        Slot->Rates.GpuDedicatedBytes = Sample->GpuDedicatedBytes;
        Table->ActiveCount++;
        if (RatesOut)
            *RatesOut = Slot->Rates;
        return 1;
    }

    Slot = &Table->Slots[FoundIdx];
    Slot->Generation = Table->CurrentGeneration;

    /* Detect PID reuse via CreateTime100ns change or clock regression -> reset baseline cleanly */
    if (Slot->Prev.CreateTime100ns != Sample->CreateTime100ns || Timestamp100ns <= Slot->PrevTimestamp100ns)
    {
        Slot->Prev = *Sample;
        Slot->PrevTimestamp100ns = Timestamp100ns;
        memset(&Slot->Rates, 0, sizeof(Slot->Rates));
        Slot->Rates.Pid = Sample->Pid;
        Slot->Rates.GpuDedicatedBytes = Sample->GpuDedicatedBytes;
        if (RatesOut)
            *RatesOut = Slot->Rates;
        return 1;
    }

    {
        uint64_t Elapsed = Timestamp100ns - Slot->PrevTimestamp100ns;
        uint64_t DiskDelta;
        uint64_t NetDelta;
        uint64_t GpuDelta;
        uint64_t GpuPermille;

        if (Elapsed < TM_MIN_ELAPSED_100NS)
            Elapsed = TM_MIN_ELAPSED_100NS;

        DiskDelta = SaturatingAdd(SafeDelta(Sample->DiskReadBytes, Slot->Prev.DiskReadBytes),
                                  SafeDelta(Sample->DiskWriteBytes, Slot->Prev.DiskWriteBytes));
        NetDelta = SaturatingAdd(SafeDelta(Sample->NetRecvBytes, Slot->Prev.NetRecvBytes),
                                 SafeDelta(Sample->NetSendBytes, Slot->Prev.NetSendBytes));
        GpuDelta = SafeDelta(Sample->GpuEngineTime100ns, Slot->Prev.GpuEngineTime100ns);

        if (GpuDelta <= (UINT64_MAX / 1000ULL))
            GpuPermille = (GpuDelta * 1000ULL) / Elapsed;
        else
            GpuPermille = 1000ULL;
        if (GpuPermille > 1000ULL)
            GpuPermille = 1000ULL;

        Slot->Rates.Pid = Sample->Pid;
        Slot->Rates.DiskBytesPerSec = ScaleBytesPerSec(DiskDelta, Elapsed);
        Slot->Rates.NetBytesPerSec = ScaleBytesPerSec(NetDelta, Elapsed);
        Slot->Rates.GpuPermille = (uint32_t)GpuPermille;
        Slot->Rates.GpuDedicatedBytes = Sample->GpuDedicatedBytes;

        Slot->Prev = *Sample;
        Slot->PrevTimestamp100ns = Timestamp100ns;
    }

    if (RatesOut)
        *RatesOut = Slot->Rates;
    return 1;
}

uint32_t TmTelemetrySweepStale(TM_PROC_TELEMETRY_TABLE *Table)
{
    uint32_t i;
    uint32_t Swept = 0U;

    if (!Table)
        return 0U;
    for (i = 0; i < TM_TELEMETRY_MAX_PROCS; ++i)
    {
        if (Table->Slots[i].InUse && Table->Slots[i].Generation != Table->CurrentGeneration)
        {
            memset(&Table->Slots[i], 0, sizeof(Table->Slots[i]));
            if (Table->ActiveCount > 0U)
                Table->ActiveCount--;
            Swept++;
        }
    }
    return Swept;
}

static uint64_t MetricScore(const TM_PROC_RATES *Rates, uint32_t MetricKind)
{
    switch (MetricKind)
    {
        case TM_METRIC_GPU:  return (uint64_t)Rates->GpuPermille;
        case TM_METRIC_DISK: return Rates->DiskBytesPerSec;
        case TM_METRIC_NET:  return Rates->NetBytesPerSec;
        default:             return 0ULL;
    }
}

uint32_t TmTelemetryTopConsumers(const TM_PROC_TELEMETRY_TABLE *Table,
                                 uint32_t MetricKind,
                                 TM_PROC_RATES *OutList,
                                 uint32_t MaxOut)
{
    uint32_t Count = 0U;
    uint32_t i;

    if (!Table || !OutList || MaxOut == 0U)
        return 0U;
    if (MetricKind != TM_METRIC_GPU && MetricKind != TM_METRIC_DISK && MetricKind != TM_METRIC_NET)
        return 0U;

    for (i = 0; i < TM_TELEMETRY_MAX_PROCS; ++i)
    {
        uint64_t Score;
        uint32_t Pos;

        if (!Table->Slots[i].InUse)
            continue;
        Score = MetricScore(&Table->Slots[i].Rates, MetricKind);

        Pos = Count;
        while (Pos > 0U && MetricScore(&OutList[Pos - 1U], MetricKind) < Score)
        {
            if (Pos < MaxOut)
                OutList[Pos] = OutList[Pos - 1U];
            Pos--;
        }
        if (Pos < MaxOut)
        {
            OutList[Pos] = Table->Slots[i].Rates;
            if (Count < MaxOut)
                Count++;
        }
    }

    return Count;
}
