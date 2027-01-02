/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test FilePipeInformation mode validation on named pipes
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"
#include <ndk/iofuncs.h>

START_TEST(NamedPipeInfoMode)
{
    WCHAR Name[128];
    HANDLE Server, Client;
    FILE_PIPE_INFORMATION Info;
    IO_STATUS_BLOCK IoStatus;
    NTSTATUS Status;

    StringCchPrintfW(Name, ARRAYSIZE(Name), L"\\\\.\\pipe\\NamedPipeInfoMode_%lu", GetCurrentProcessId());
    Server = CreateNamedPipeW(Name, PIPE_ACCESS_DUPLEX,
                              PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
                              1, 4096, 4096, 0, NULL);
    ok(Server != INVALID_HANDLE_VALUE, "CreateNamedPipeW failed: %lu\n", GetLastError());
    if (Server != INVALID_HANDLE_VALUE)
    {
        Client = CreateFileW(Name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        ok(Client != INVALID_HANDLE_VALUE, "CreateFileW failed: %lu\n", GetLastError());
        if (Client != INVALID_HANDLE_VALUE)
        {
            /* Invalid ReadMode and CompletionMode values must be rejected with STATUS_INVALID_PARAMETER */
            Info.ReadMode = 2;
            Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
            Status = NtSetInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_INVALID_PARAMETER);

            Info.ReadMode = 0x100;
            Info.CompletionMode = FILE_PIPE_QUEUE_OPERATION;
            Status = NtSetInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_INVALID_PARAMETER);

            Info.ReadMode = FILE_PIPE_MESSAGE_MODE;
            Info.CompletionMode = 2;
            Status = NtSetInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_INVALID_PARAMETER);

            Info.ReadMode = FILE_PIPE_MESSAGE_MODE;
            Info.CompletionMode = 0x100;
            Status = NtSetInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_INVALID_PARAMETER);

            /* Valid switch to byte read mode + complete operation succeeds and reads back */
            Info.ReadMode = FILE_PIPE_BYTE_STREAM_MODE;
            Info.CompletionMode = FILE_PIPE_COMPLETE_OPERATION;
            Status = NtSetInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_SUCCESS);

            memset(&Info, 0xAA, sizeof(Info));
            Status = NtQueryInformationFile(Server, &IoStatus, &Info, sizeof(Info), FilePipeInformation);
            ok_hex(Status, STATUS_SUCCESS);
            ok_dec(Info.ReadMode, FILE_PIPE_BYTE_STREAM_MODE);
            ok_dec(Info.CompletionMode, FILE_PIPE_COMPLETE_OPERATION);

            CloseHandle(Client);
        }
        CloseHandle(Server);
    }
}
