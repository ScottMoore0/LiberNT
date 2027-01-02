/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows.Graphics.Capture session state and DisplayId classification tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include "dll/win32/graphicscapture/session_state.c"

int main(void)
{
    WGC_SESSION_STATE State;
    int Val = -1;

    /* DisplayId classification matching Windows 11 24H2 */
    HOST_CHECK(wgc_classify_display_id(0ULL, 0) == WGC_DISPLAY_ALL_DISPLAYS);
    HOST_CHECK(wgc_classify_display_id(0ULL, 1) == WGC_DISPLAY_ALL_DISPLAYS);
    HOST_CHECK(wgc_classify_display_id(0x00010001ULL, 1) == WGC_DISPLAY_MONITOR);
    HOST_CHECK(wgc_classify_display_id(0xDEADBEEFULL, 0) == WGC_DISPLAY_INVALID);

    /* Initial session state: cursor enabled = 1, border required = 1, open, not started */
    wgc_session_state_init(&State);
    HOST_CHECK(wgc_session_state_get_cursor(&State, &Val) == WGC_STATE_OK && Val == 1);
    HOST_CHECK(wgc_session_state_get_border(&State, &Val) == WGC_STATE_OK && Val == 1);

    /* StartCapture first time -> OK; after mark_started, second call -> ALREADY_STARTED (no-op S_OK) */
    HOST_CHECK(wgc_session_state_begin_start(&State) == WGC_STATE_OK);
    wgc_session_state_mark_started(&State);
    HOST_CHECK(wgc_session_state_begin_start(&State) == WGC_STATE_ALREADY_STARTED);

    /* Mutate properties while open */
    HOST_CHECK(wgc_session_state_set_cursor(&State, 0) == WGC_STATE_OK);
    HOST_CHECK(wgc_session_state_get_cursor(&State, &Val) == WGC_STATE_OK && Val == 0);
    HOST_CHECK(wgc_session_state_set_border(&State, 0) == WGC_STATE_OK);
    HOST_CHECK(wgc_session_state_get_border(&State, &Val) == WGC_STATE_OK && Val == 0);

    /* Close session: StartCapture and property setters return CLOSED (RO_E_CLOSED), getters remain OK */
    wgc_session_state_close(&State);
    HOST_CHECK(wgc_session_state_begin_start(&State) == WGC_STATE_CLOSED);
    HOST_CHECK(wgc_session_state_set_cursor(&State, 1) == WGC_STATE_CLOSED);
    HOST_CHECK(wgc_session_state_set_border(&State, 1) == WGC_STATE_CLOSED);
    HOST_CHECK(wgc_session_state_get_cursor(&State, &Val) == WGC_STATE_OK && Val == 0);
    HOST_CHECK(wgc_session_state_get_border(&State, &Val) == WGC_STATE_OK && Val == 0);

    /* NULL pointer guards */
    HOST_CHECK(wgc_session_state_begin_start(NULL) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_session_state_get_cursor(&State, NULL) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_session_state_get_cursor(NULL, &Val) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_session_state_set_cursor(NULL, 1) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_session_state_get_border(&State, NULL) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_session_state_set_border(NULL, 1) == WGC_STATE_INVALID_ARG);

    HOST_CHECK(wgc_validate_frame_pool_params(2, 1280, 720, WGC_PIXFMT_BGRA8) == WGC_STATE_OK);
    HOST_CHECK(wgc_validate_frame_pool_params(1, 1920, 1080, WGC_PIXFMT_RGBA16F) == WGC_STATE_OK);
    HOST_CHECK(wgc_validate_frame_pool_params(0, 1280, 720, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(WGC_MAX_FRAME_POOL_BUFFERS + 1, 1280, 720, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(2, 0, 720, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(2, 1280, 0, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(2, WGC_MAX_FRAME_POOL_DIM + 1, 720, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(2, 1280, WGC_MAX_FRAME_POOL_DIM + 1, WGC_PIXFMT_BGRA8) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_validate_frame_pool_params(2, 1280, 720, 28) == WGC_STATE_INVALID_ARG);
    HOST_CHECK(wgc_pool_can_add_handler(0) == WGC_STATE_OK);
    HOST_CHECK(wgc_pool_can_add_handler(1) == WGC_STATE_CLOSED);

    return HOST_CHECK_DONE();
}
