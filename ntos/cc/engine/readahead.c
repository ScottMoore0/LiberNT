/*
 * PROJECT:     LiberNT Cache Manager
 * FILE:        ntoskrnl/cc/engine/readahead.c
 * PURPOSE:     Cached file read-ahead
 *
 * SPDX-FileCopyrightText: 2026 Ahmed ARIF
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include "../include/ccengine.h"

VOID
CcReadAheadInitialize(
    _Out_ PCC_READ_AHEAD State)
{
    RtlZeroMemory(State, sizeof(*State));
    State->Granularity = CC_READ_AHEAD_DEFAULT;
}

BOOLEAN
CcReadAheadNote(
    _Inout_ PCC_READ_AHEAD State,
    _In_ ULONG64 FileOffset,
    _In_ ULONG Length,
    _In_ ULONG64 FileSize,
    _Out_ PULONG64 AheadOffset,
    _Out_ PULONG AheadLength)
{
    ULONG64 End = FileOffset + Length;
    ULONG64 BaseWindow;
    ULONG64 Window;
    ULONG64 From;
    ULONG64 To;
    ULONG Shift;

    *AheadOffset = 0;
    *AheadLength = 0;

    if (State->Disabled || Length == 0 || End < FileOffset)
        return FALSE;

    if (FileOffset == State->LastEnd)
    {
        State->SequentialHits++;
    }
    else
    {
        State->SequentialHits = 0;
        State->AheadEnd = 0;
    }

    State->LastEnd = End;

    if (State->SequentialHits < CC_SEQUENTIAL_HITS)
        return FALSE;

    BaseWindow = (Length > State->Granularity) ? (ULONG64)Length : (ULONG64)State->Granularity;
    Shift = (State->SequentialHits > 14) ? 7 : (State->SequentialHits / 2);
    Window = BaseWindow << Shift;
    if (Window > CC_READ_AHEAD_MAX || Window < BaseWindow)
        Window = CC_READ_AHEAD_MAX;

    if (State->AheadEnd >= End + Window / 2)
        return FALSE;

    From = (State->AheadEnd > End) ? State->AheadEnd : End;
    To = End + Window;
    if (To < End || To > FileSize)
        To = FileSize;

    if (From >= To)
        return FALSE;

    if (To - From > MAXULONG)
        To = From + MAXULONG;

    State->AheadEnd = To;
    *AheadOffset = From;
    *AheadLength = (ULONG)(To - From);
    return TRUE;
}
