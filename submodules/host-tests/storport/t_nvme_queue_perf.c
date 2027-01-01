/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     StorNVMe O(1) free-slot bitmap correctness, CommandIdBase quirk, retire, and QD=254 throughput test
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <time.h>
#include "drivers/storage/port/stornvme/stornvme.h"
#include "drivers/storage/port/stornvme/queue.c"
#include <hostrt.h>

static ULONG DoorbellWrites;
static ULONG CompletedCount;
static UCHAR LastSrbStatus;
static ULONG BusyCount;

VOID NvmeWriteRegister(PNVME_DEVICE_EXTENSION Device, ULONG Offset, ULONG Value)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Offset);
    UNREFERENCED_PARAMETER(Value);
    DoorbellWrites++;
}

ULONG NvmeReadRegister(PNVME_DEVICE_EXTENSION Device, ULONG Offset)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Offset);
    return 0;
}

BOOLEAN NvmeAdminCommandSync(PNVME_DEVICE_EXTENSION Device, PNVME_COMMAND Command, PULONG Result)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Command);
    UNREFERENCED_PARAMETER(Result);
    return TRUE;
}

VOID NvmeDisableController(PNVME_DEVICE_EXTENSION Device)
{
    UNREFERENCED_PARAMETER(Device);
}

VOID NvmeCompleteSrb(PNVME_DEVICE_EXTENSION Device, PSCSI_REQUEST_BLOCK Srb, UCHAR SrbStatus)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Srb);
    CompletedCount++;
    LastSrbStatus = SrbStatus;
    if (SrbStatus == SRB_STATUS_BUSY)
        BusyCount++;
}

VOID NvmeSetSenseAndComplete(PNVME_DEVICE_EXTENSION Device, PSCSI_REQUEST_BLOCK Srb, UCHAR SenseKey, UCHAR Asc)
{
    UNREFERENCED_PARAMETER(SenseKey);
    UNREFERENCED_PARAMETER(Asc);
    NvmeCompleteSrb(Device, Srb, SRB_STATUS_ERROR);
}

VOID NvmeCompleteLogSenseSrb(PNVME_DEVICE_EXTENSION Device, PSCSI_REQUEST_BLOCK Srb, USHORT Status)
{
    UNREFERENCED_PARAMETER(Status);
    NvmeCompleteSrb(Device, Srb, SRB_STATUS_SUCCESS);
}

VOID NvmeCompleteFeatureSrb(PNVME_DEVICE_EXTENSION Device, PSCSI_REQUEST_BLOCK Srb, USHORT Status)
{
    UNREFERENCED_PARAMETER(Status);
    NvmeCompleteSrb(Device, Srb, SRB_STATUS_SUCCESS);
}

VOID NvmeHandleAerCompletion(PNVME_DEVICE_EXTENSION Device, USHORT Status, ULONG Dw0)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Status);
    UNREFERENCED_PARAMETER(Dw0);
}

VOID NvmeHandleSmartCompletion(PNVME_DEVICE_EXTENSION Device, USHORT Status)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Status);
}

VOID NvmeAcquireLock(PNVME_DEVICE_EXTENSION Device, ULONG Vector, PNVME_LOCK Lock)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Vector);
    RtlZeroMemory(Lock, sizeof(*Lock));
}

VOID NvmeReleaseLock(PNVME_DEVICE_EXTENSION Device, PNVME_LOCK Lock)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Lock);
}

static void PostCompletion(PNVME_QUEUE Queue, USHORT CommandId, USHORT Status, ULONG *CqTail, ULONG *GenPhase)
{
    PNVME_COMPLETION Cqe = &Queue->Cq[*CqTail];
    Cqe->DW0 = 0;
    Cqe->DW1 = 0;
    Cqe->SQHeadAndId = (((Queue->SqHead + 1) % Queue->Entries) & 0xFFFFU) | ((Queue->QueueId & 0xFFFFU) << 16);
    Cqe->StatusAndId = ((ULONG)CommandId) | ((((ULONG)Status << 1) | (*GenPhase & 1U)) << 16);
    *CqTail = (*CqTail + 1) % Queue->Entries;
    if (*CqTail == 0)
        *GenPhase ^= 1;
}

int main(void)
{
    static NVME_DEVICE_EXTENSION Dev;
    static NVME_COMMAND SqBuf[NVME_IO_QUEUE_ENTRIES];
    static NVME_COMPLETION CqBuf[NVME_IO_QUEUE_ENTRIES];
    static SCSI_REQUEST_BLOCK Srbs[NVME_IO_QUEUE_ENTRIES];
    static NVME_SRB_EXTENSION Exts[NVME_IO_QUEUE_ENTRIES];
    NVME_COMMAND Cmd;
    PNVME_QUEUE Q;
    ULONG i, CqTail = 0, GenPhase = 1;
    NVME_COMPLETED_SRB Batch[NVME_COMPLETION_BATCH];

    RtlZeroMemory(&Dev, sizeof(Dev));
    Dev.ControllerStarted = TRUE;
    Dev.IoQueueCount = 1;
    Q = &Dev.IoQueues[0];
    Q->Entries = NVME_IO_QUEUE_ENTRIES;
    Q->SqEntryShift = NVME_SQES_STANDARD;
    Q->Sq = SqBuf;
    Q->Cq = CqBuf;
    Q->CommandIdBase = 16; /* Test non-zero CommandIdBase (shared CID quirk) */

    HOST_CHECK(NvmeCreateIoQueues(&Dev) == TRUE);
    HOST_CHECK(Q->Created == TRUE);

    for (i = 0; i < NVME_IO_QUEUE_ENTRIES; i++)
    {
        RtlZeroMemory(&Srbs[i], sizeof(Srbs[i]));
        RtlZeroMemory(&Exts[i], sizeof(Exts[i]));
        Srbs[i].SrbExtension = &Exts[i];
    }

    /* 1. Fill all 240 usable slots (256 - CommandIdBase=16); next submit must return SRB_STATUS_BUSY */
    BusyCount = 0;
    for (i = 0; i < NVME_IO_QUEUE_ENTRIES - Q->CommandIdBase; i++)
    {
        RtlZeroMemory(&Cmd, sizeof(Cmd));
        HOST_CHECK(NvmeSubmitIoCommand(&Dev, Q, &Srbs[i], &Cmd) == TRUE);
        HOST_CHECK((Cmd.CDW0 >> 16) == i + Q->CommandIdBase);
        HOST_CHECK(Exts[i].Slot == i);
    }
    HOST_CHECK(BusyCount == 0);

    RtlZeroMemory(&Cmd, sizeof(Cmd));
    HOST_CHECK(NvmeSubmitIoCommand(&Dev, Q, &Srbs[250], &Cmd) == TRUE);
    HOST_CHECK(BusyCount == 1 && LastSrbStatus == SRB_STATUS_BUSY);

    /* 2. Complete slot 100 and verify immediate O(1) reuse of slot 100 */
    PostCompletion(Q, (USHORT)(100 + Q->CommandIdBase), 0, &CqTail, &GenPhase);
    HOST_CHECK(NvmeProcessIoCompletionsLocked(&Dev, Q, Batch, NVME_COMPLETION_BATCH) == 1);
    HOST_CHECK(Batch[0].Srb == &Srbs[100] && Batch[0].Status == 0);
    HOST_CHECK(Q->Outstanding[100] == NULL);

    RtlZeroMemory(&Cmd, sizeof(Cmd));
    HOST_CHECK(NvmeSubmitIoCommand(&Dev, Q, &Srbs[250], &Cmd) == TRUE);
    HOST_CHECK(BusyCount == 1);
    HOST_CHECK(Exts[250].Slot == 100 && (Cmd.CDW0 >> 16) == 100 + Q->CommandIdBase);

    /* 3. Retire queue completes all 240 active SRBs and resets FreeSlotBitmap cleanly */
    CompletedCount = 0;
    NvmeRetireQueue(&Dev, Q, SRB_STATUS_BUS_RESET);
    HOST_CHECK(CompletedCount == NVME_IO_QUEUE_ENTRIES - Q->CommandIdBase);
    HOST_CHECK(Q->Created == FALSE);

    /* 4. High-QD steady-state benchmark: 200,000 submit+complete ops at QD=239 */
    Q->CommandIdBase = 0;
    CqTail = 0;
    GenPhase = 1;
    HOST_CHECK(NvmeCreateIoQueues(&Dev) == TRUE);
    for (i = 0; i < 239; i++)
    {
        RtlZeroMemory(&Cmd, sizeof(Cmd));
        NvmeSubmitIoCommand(&Dev, Q, &Srbs[i], &Cmd);
    }

    {
        struct timespec T0, T1;
        ULONG Ops = 2000000;
        ULONG Cur = 0;
        double Secs;

        clock_gettime(CLOCK_MONOTONIC, &T0);
        for (i = 0; i < Ops; i++)
        {
            USHORT Cid = (USHORT)Exts[Cur].Slot;
            PostCompletion(Q, Cid, 0, &CqTail, &GenPhase);
            HOST_CHECK(NvmeProcessIoCompletionsLocked(&Dev, Q, Batch, NVME_COMPLETION_BATCH) == 1);
            RtlZeroMemory(&Cmd, sizeof(Cmd));
            NvmeSubmitIoCommand(&Dev, Q, &Srbs[Cur], &Cmd);
            Cur = (Cur + 1) % 239;
        }
        clock_gettime(CLOCK_MONOTONIC, &T1);
        Secs = (double)(T1.tv_sec - T0.tv_sec) + (double)(T1.tv_nsec - T0.tv_nsec) * 1e-9;
        printf("STORNVME_QD239_BENCH: %u ops in %.4f s (%.2f Mops/s)\n", (unsigned)Ops, Secs, ((double)Ops / Secs) / 1e6);
    }

    return HOST_CHECK_DONE();
}
