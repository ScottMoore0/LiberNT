/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify NpSetPipeInfo rejects out-of-range ReadMode and CompletionMode values
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/filesystems/npfs/fileinfo.c"
#include <hostrt.h>

static ULONG NotifyCalls;

VOID
NTAPI
NpCheckForNotify(IN PNP_DCB Dcb,
                 IN BOOLEAN SecondList,
                 IN PLIST_ENTRY List)
{
    (void)Dcb;
    (void)SecondList;
    (void)List;
    NotifyCalls++;
}

NODE_TYPE_CODE
NTAPI
NpDecodeFileObject(IN PFILE_OBJECT FileObject,
                   OUT PVOID *PrimaryContext OPTIONAL,
                   OUT PNP_CCB *Ccb,
                   OUT PULONG NamedPipeEnd OPTIONAL)
{
    (void)FileObject;
    if (PrimaryContext) *PrimaryContext = NULL;
    if (Ccb) *Ccb = NULL;
    if (NamedPipeEnd) *NamedPipeEnd = 0;
    return 0;
}

static VOID
InitPipe(PNP_FCB Fcb, PNP_CCB Ccb, ULONG PipeType)
{
    RtlZeroMemory(Fcb, sizeof(*Fcb));
    RtlZeroMemory(Ccb, sizeof(*Ccb));
    Fcb->NamedPipeType = PipeType;
    Ccb->Fcb = Fcb;
    Ccb->ReadMode[FILE_PIPE_SERVER_END] = (UCHAR)PipeType;
    Ccb->CompletionMode[FILE_PIPE_SERVER_END] = FILE_PIPE_QUEUE_OPERATION;
    Ccb->DataQueue[FILE_PIPE_INBOUND].QueueState = Empty;
    Ccb->DataQueue[FILE_PIPE_OUTBOUND].QueueState = Empty;
    NotifyCalls = 0;
}

int main(void)
{
    NP_FCB Fcb;
    NP_CCB Ccb;
    FILE_PIPE_INFORMATION Info;
    LIST_ENTRY Deferred;

    InitializeListHead(&Deferred);

    /* Message pipe: invalid ReadMode values (2, 0x100, 0xFFFFFFFF) rejected without mutating state */
    InitPipe(&Fcb, &Ccb, FILE_PIPE_MESSAGE_TYPE);
    Info.ReadMode = 2;
    Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_MESSAGE_MODE && NotifyCalls == 0);

    Info.ReadMode = 0x100;
    Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_MESSAGE_MODE && NotifyCalls == 0);

    Info.ReadMode = 0xFFFFFFFFUL;
    Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_MESSAGE_MODE && NotifyCalls == 0);

    /* Invalid CompletionMode values (2, 0x100, 0x101) rejected without mutating state */
    Info.ReadMode = FILE_PIPE_BYTE_STREAM_MODE;
    Info.CompletionMode = 2;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_MESSAGE_MODE);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_SERVER_END] == FILE_PIPE_QUEUE_OPERATION && NotifyCalls == 0);

    Info.CompletionMode = 0x100;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_SERVER_END] == FILE_PIPE_QUEUE_OPERATION && NotifyCalls == 0);

    Info.CompletionMode = 0x101;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_SERVER_END] == FILE_PIPE_QUEUE_OPERATION && NotifyCalls == 0);

    /* Valid transitions on message pipe succeed */
    Info.ReadMode = FILE_PIPE_BYTE_STREAM_MODE;
    Info.CompletionMode = FILE_PIPE_COMPLETE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_SUCCESS);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_BYTE_STREAM_MODE);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_SERVER_END] == FILE_PIPE_COMPLETE_OPERATION);
    HOST_CHECK(NotifyCalls == 1);

    /* Switching back to message mode and queue operation succeeds */
    Info.ReadMode = FILE_PIPE_MESSAGE_MODE;
    Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_SERVER_END, &Deferred) == STATUS_SUCCESS);
    HOST_CHECK(Ccb.ReadMode[FILE_PIPE_SERVER_END] == FILE_PIPE_MESSAGE_MODE);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_SERVER_END] == FILE_PIPE_QUEUE_OPERATION);

    /* Byte-stream pipe rejects FILE_PIPE_MESSAGE_MODE and invalid modes */
    InitPipe(&Fcb, &Ccb, FILE_PIPE_BYTE_STREAM_TYPE);
    Info.ReadMode = FILE_PIPE_MESSAGE_MODE;
    Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_CLIENT_END, &Deferred) == STATUS_INVALID_PARAMETER);

    Info.ReadMode = FILE_PIPE_BYTE_STREAM_MODE;
    Info.CompletionMode = FILE_PIPE_COMPLETE_OPERATION;
    Ccb.DataQueue[FILE_PIPE_OUTBOUND].QueueState = ReadEntries;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_CLIENT_END, &Deferred) == STATUS_PIPE_BUSY);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_CLIENT_END] == FILE_PIPE_QUEUE_OPERATION);

    Ccb.DataQueue[FILE_PIPE_OUTBOUND].QueueState = Empty;
    HOST_CHECK(NpSetPipeInfo(&Fcb, &Ccb, &Info, FILE_PIPE_CLIENT_END, &Deferred) == STATUS_SUCCESS);
    HOST_CHECK(Ccb.CompletionMode[FILE_PIPE_CLIENT_END] == FILE_PIPE_COMPLETE_OPERATION);

    return HOST_CHECK_DONE();
}
