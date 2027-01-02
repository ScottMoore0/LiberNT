/*
 * PROJECT:     LiberNT Graphics Capture
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows.Graphics.Capture session state machine and DisplayId classification core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <stddef.h>
#include "session_state.h"

void wgc_session_state_init(WGC_SESSION_STATE *State)
{
    if (!State)
        return;
    State->Started = 0;
    State->Closed = 0;
    State->CursorEnabled = 1;
    State->BorderRequired = 1;
}

int wgc_session_state_begin_start(WGC_SESSION_STATE *State)
{
    if (!State)
        return WGC_STATE_INVALID_ARG;
    if (State->Closed)
        return WGC_STATE_CLOSED;
    if (State->Started)
        return WGC_STATE_ALREADY_STARTED;
    return WGC_STATE_OK;
}

void wgc_session_state_mark_started(WGC_SESSION_STATE *State)
{
    if (State && !State->Closed)
        State->Started = 1;
}

void wgc_session_state_close(WGC_SESSION_STATE *State)
{
    if (State)
        State->Closed = 1;
}

int wgc_session_state_get_cursor(const WGC_SESSION_STATE *State, int *ValueOut)
{
    if (!State || !ValueOut)
        return WGC_STATE_INVALID_ARG;
    *ValueOut = State->CursorEnabled ? 1 : 0;
    return WGC_STATE_OK;
}

int wgc_session_state_set_cursor(WGC_SESSION_STATE *State, int Value)
{
    if (!State)
        return WGC_STATE_INVALID_ARG;
    if (State->Closed)
        return WGC_STATE_CLOSED;
    State->CursorEnabled = Value ? 1 : 0;
    return WGC_STATE_OK;
}

int wgc_session_state_get_border(const WGC_SESSION_STATE *State, int *ValueOut)
{
    if (!State || !ValueOut)
        return WGC_STATE_INVALID_ARG;
    *ValueOut = State->BorderRequired ? 1 : 0;
    return WGC_STATE_OK;
}

int wgc_session_state_set_border(WGC_SESSION_STATE *State, int Value)
{
    if (!State)
        return WGC_STATE_INVALID_ARG;
    if (State->Closed)
        return WGC_STATE_CLOSED;
    State->BorderRequired = Value ? 1 : 0;
    return WGC_STATE_OK;
}

int wgc_classify_display_id(uint64_t DisplayIdValue, int MonitorValid)
{
    if (DisplayIdValue == 0ULL)
        return WGC_DISPLAY_ALL_DISPLAYS;
    if (MonitorValid)
        return WGC_DISPLAY_MONITOR;
    return WGC_DISPLAY_INVALID;
}
