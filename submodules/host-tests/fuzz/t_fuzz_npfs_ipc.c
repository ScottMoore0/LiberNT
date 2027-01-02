/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Deterministic ASan/UBSan corpus fuzzer for NPFS data queues, reads, and quota invariants
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/filesystems/npfs/datasup.c"
#undef NPFS_BUGCHECK_FILE_ID
#include "drivers/filesystems/npfs/readsup.c"
#include <hostrt.h>

static ULONGLONG FuzzState = 0x9E3779B97F4A7C15ULL;

static ULONG FuzzNext(VOID)
{
    ULONGLONG x = FuzzState;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    FuzzState = x;
    return (ULONG)((x * 0x2545F4914F6CDD1DULL) >> 32);
}

NTSTATUS
NTAPI
NpGetClientSecurityContext(IN ULONG NamedPipeEnd,
                           IN PNP_CCB Ccb,
                           IN PETHREAD Thread,
                           IN PSECURITY_CLIENT_CONTEXT *Context)
{
    (void)NamedPipeEnd; (void)Ccb; (void)Thread;
    *Context = NULL;
    return STATUS_SUCCESS;
}

VOID NTAPI NpFreeClientSecurityContext(IN PSECURITY_CLIENT_CONTEXT ClientContext) { (void)ClientContext; }
VOID NTAPI NpCopyClientContext(IN PNP_CCB Ccb, IN PNP_DATA_QUEUE_ENTRY DataQueueEntry) { (void)Ccb; (void)DataQueueEntry; }

static VOID FreeDeferredIrps(IN PLIST_ENTRY List)
{
    while (!IsListEmpty(List))
    {
        PLIST_ENTRY Entry = RemoveHeadList(List);
        PIRP Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        IoFreeIrp(Irp);
    }
}

static VOID CheckQueueInvariants(IN PNP_DATA_QUEUE Queue)
{
    PLIST_ENTRY Entry;
    ULONG Entries = 0;
    ULONG Bytes = 0;
    ULONG QuotaSum = 0;

    HOST_CHECK(Queue->QuotaUsed <= Queue->Quota);
    for (Entry = Queue->Queue.Flink; Entry != &Queue->Queue; Entry = Entry->Flink)
    {
        PNP_DATA_QUEUE_ENTRY Data = CONTAINING_RECORD(Entry, NP_DATA_QUEUE_ENTRY, QueueEntry);
        Entries++;
        Bytes += Data->DataSize;
        QuotaSum += Data->QuotaInEntry;
    }
    HOST_CHECK(Entries == Queue->EntriesInQueue);
    HOST_CHECK(Bytes == Queue->BytesInQueue);
    HOST_CHECK(QuotaSum == Queue->QuotaUsed);
    if (Entries == 0)
    {
        HOST_CHECK(Queue->QueueState == Empty);
        HOST_CHECK(Queue->ByteOffset == 0);
    }
    else
    {
        PNP_DATA_QUEUE_ENTRY Head = CONTAINING_RECORD(Queue->Queue.Flink, NP_DATA_QUEUE_ENTRY, QueueEntry);
        HOST_CHECK(Queue->ByteOffset <= Head->DataSize);
    }
}

int main(void)
{
    static const ULONG SeedQuotas[] = { 0, 1, 16, 64, 256, 1024 };
    UCHAR SrcBuf[512];
    UCHAR DstBuf[512];
    ULONG Trial;

    for (Trial = 0; Trial < sizeof(SrcBuf); ++Trial)
        SrcBuf[Trial] = (UCHAR)(Trial * 131 + 17);

    /* Deterministic corpus: 600 randomized multi-op pipe sessions across quotas & modes */
    for (Trial = 0; Trial < 600; ++Trial)
    {
        NP_DATA_QUEUE Queue;
        NP_CCB Ccb;
        LIST_ENTRY Deferred;
        ULONG Quota = SeedQuotas[Trial % ARRAYSIZE(SeedQuotas)];
        ULONG Step;

        RtlZeroMemory(&Ccb, sizeof(Ccb));
        InitializeListHead(&Deferred);
        HOST_CHECK(NpInitializeDataQueue(&Queue, Quota) == STATUS_SUCCESS);

        for (Step = 0; Step < 12; ++Step)
        {
            ULONG Op = FuzzNext() % 4;
            if (Op <= 1 && Queue.EntriesInQueue < 8)
            {
                /* Write 0..300 bytes (including 0-byte messages and over-quota writes) */
                ULONG Size = (FuzzNext() % 7 == 0) ? 0 : (FuzzNext() % 300);
                PIRP Irp = IoAllocateIrp(1, FALSE);
                NTSTATUS Status;
                if (!Irp) continue;
                IoSetNextIrpStackLocation(Irp);
                Irp->UserBuffer = SrcBuf;
                Status = NpAddDataQueueEntry(FILE_PIPE_SERVER_END, &Ccb, &Queue, WriteEntries,
                                             Buffered, Size, Irp, SrcBuf, 0);
                if (Status != STATUS_PENDING)
                    IoFreeIrp(Irp);
                CheckQueueInvariants(&Queue);
            }
            else if (Queue.QueueState == WriteEntries)
            {
                BOOLEAN Peek = (Op == 2);
                ULONG ReadLen = (FuzzNext() % 5 == 0) ? 0 : (FuzzNext() % 320);
                ULONG Mode = (FuzzNext() & 1) ? FILE_PIPE_MESSAGE_MODE : FILE_PIPE_BYTE_STREAM_MODE;
                IO_STATUS_BLOCK IoStatus = NpReadDataQueue(&Queue, Peek, FALSE, DstBuf, ReadLen, Mode, &Ccb, &Deferred);
                HOST_CHECK(IoStatus.Information <= ReadLen);
                FreeDeferredIrps(&Deferred);
                CheckQueueInvariants(&Queue);
            }
        }

        /* Drain remaining entries cleanly so ASan verifies zero leaks */
        while (Queue.QueueState == WriteEntries)
        {
            PIRP Irp = NpRemoveDataQueueEntry(&Queue, FALSE, &Deferred);
            if (Irp) IoFreeIrp(Irp);
            FreeDeferredIrps(&Deferred);
        }
        CheckQueueInvariants(&Queue);
        HOST_CHECK(NpUninitializeDataQueue(&Queue) == STATUS_SUCCESS);
    }

    return HOST_CHECK_DONE();
}
