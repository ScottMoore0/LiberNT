/*
 * PROJECT:     LiberNT Graphics Capture
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows.Graphics.Capture session state machine and DisplayId classification core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_GRAPHICSCAPTURE_SESSION_STATE_H
#define LIBERNT_GRAPHICSCAPTURE_SESSION_STATE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WGC_STATE_OK                0
#define WGC_STATE_ALREADY_STARTED   1
#define WGC_STATE_CLOSED            2
#define WGC_STATE_INVALID_ARG       3

#define WGC_DISPLAY_INVALID         0
#define WGC_DISPLAY_ALL_DISPLAYS    1
#define WGC_DISPLAY_MONITOR         2

typedef struct _WGC_SESSION_STATE
{
    int Started;
    int Closed;
    int CursorEnabled;
    int BorderRequired;
} WGC_SESSION_STATE;

void wgc_session_state_init(WGC_SESSION_STATE *State);
int wgc_session_state_begin_start(WGC_SESSION_STATE *State);
void wgc_session_state_mark_started(WGC_SESSION_STATE *State);
void wgc_session_state_close(WGC_SESSION_STATE *State);
int wgc_session_state_get_cursor(const WGC_SESSION_STATE *State, int *ValueOut);
int wgc_session_state_set_cursor(WGC_SESSION_STATE *State, int Value);
int wgc_session_state_get_border(const WGC_SESSION_STATE *State, int *ValueOut);
int wgc_session_state_set_border(WGC_SESSION_STATE *State, int Value);

/*
 * Classifies a Windows.Graphics.DisplayId value matching Windows 11 24H2:
 *   - 0 -> virtual screen ("All displays") capture item
 *   - non-zero with valid HMONITOR -> single monitor capture item
 *   - non-zero invalid -> NULL item (S_OK)
 */
int wgc_classify_display_id(uint64_t DisplayIdValue, int MonitorValid);

#define WGC_MAX_FRAME_POOL_BUFFERS  64
#define WGC_MAX_FRAME_POOL_DIM      16384
#define WGC_PIXFMT_RGBA16F          10
#define WGC_PIXFMT_BGRA8            87

int wgc_validate_frame_pool_params(int32_t BufferCount, int32_t Width, int32_t Height, int32_t PixelFormat);
int wgc_pool_can_add_handler(int PoolClosed);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_GRAPHICSCAPTURE_SESSION_STATE_H */
