/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Per-Monitor DPI v2 scaling, Virtual Desktops, Clipboard History, and UIA traversal tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef __LIBERNT__
#define __LIBERNT__ 1
#endif

#include <stdio.h>
#include <string.h>
#include "dll/win32/uiautomationcore/uia_snap_tree.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

int main(void)
{
    /* 1. Per-Monitor DPI v2 rect scaling & mixed-DPI dual-monitor point mapping */
    {
        SHELL_RECT Win = { 100, 50, 900, 650 }; /* 800x600 at 96 DPI */
        SHELL_RECT Scaled;
        SHELL_RECT Mon1 = { 0, 0, 1920, 1080 };       /* 100% (96 DPI) */
        SHELL_RECT Mon2 = { 1920, 0, 5760, 2160 };    /* 200% (192 DPI) */
        int32_t Ox = 0, Oy = 0;

        CHECK(ShellScaleRectForDpi(&Win, 96U, 192U, &Scaled) == 1);
        CHECK(Scaled.Left == 100 && Scaled.Top == 50);
        CHECK((Scaled.Right - Scaled.Left) == 1600 && (Scaled.Bottom - Scaled.Top) == 1200);

        CHECK(ShellScaleRectForDpi(&Scaled, 192U, 144U, &Scaled) == 1); /* 150% */
        CHECK((Scaled.Right - Scaled.Left) == 1200 && (Scaled.Bottom - Scaled.Top) == 900);

        CHECK(ShellMapPointAcrossMonitors(&Mon1, 96U, &Mon2, 192U, 960, 540, &Ox, &Oy) == 1);
        CHECK(Ox == 1920 + 1920 && Oy == 1080);

        /* Invalid degenerate rect rejected */
        Win.Right = Win.Left;
        CHECK(ShellScaleRectForDpi(&Win, 96U, 192U, &Scaled) == 0);
    }

    /* 2. Virtual Desktops: create, switch, pin, move, remove active desktop with window reassignment */
    {
        SHELL_VDESKTOP_MGR Mgr;
        uint32_t D2, D3;

        ShellVDesktopInit(&Mgr);
        CHECK(Mgr.DesktopCount == 1U && Mgr.ActiveDesktopId == 1U);
        /* Cannot remove last remaining desktop */
        CHECK(ShellVDesktopRemove(&Mgr, 1U) == 0);

        D2 = ShellVDesktopCreate(&Mgr, "Work");
        D3 = ShellVDesktopCreate(&Mgr, "Media");
        CHECK(D2 == 2U && D3 == 3U && Mgr.DesktopCount == 3U);

        CHECK(ShellVDesktopAttachWindow(&Mgr, 1001U, 1U) == 1);
        CHECK(ShellVDesktopAttachWindow(&Mgr, 1002U, D2) == 1);
        CHECK(ShellVDesktopPinWindow(&Mgr, 1001U, 1) == 1);

        CHECK(ShellVDesktopSwitch(&Mgr, D2) == 1);
        CHECK(ShellVDesktopIsWindowVisible(&Mgr, 1001U) == 1); /* Pinned visible everywhere */
        CHECK(ShellVDesktopIsWindowVisible(&Mgr, 1002U) == 1);

        /* Removing active D2 switches active to fallback (1) and moves window 1002 to 1 */
        CHECK(ShellVDesktopRemove(&Mgr, D2) == 1);
        CHECK(Mgr.ActiveDesktopId == 1U && Mgr.DesktopCount == 2U);
        CHECK(ShellVDesktopIsWindowVisible(&Mgr, 1002U) == 1);
        CHECK(ShellVDesktopMoveWindow(&Mgr, 1002U, D3) == 1);
        CHECK(ShellVDesktopIsWindowVisible(&Mgr, 1002U) == 0);
    }

    /* 3. Clipboard History (Win+V): dedup, pin-safe eviction at capacity 25, clear unpinned */
    {
        SHELL_CLIPBOARD_HISTORY Hist;
        uint32_t FirstId, DupId, i;
        char Buf[32];

        ShellClipHistoryInit(&Hist);
        CHECK(ShellClipHistoryPush(&Hist, 1U, "") == 0U);
        FirstId = ShellClipHistoryPush(&Hist, 1U, "pinned-secret");
        CHECK(FirstId == 1U);
        CHECK(ShellClipHistoryPin(&Hist, FirstId, 1) == 1);

        for (i = 0; i < SHELL_CLIP_MAX_ITEMS + 5U; ++i)
        {
            snprintf(Buf, sizeof(Buf), "clip-item-%u", i);
            CHECK(ShellClipHistoryPush(&Hist, 1U, Buf) != 0U);
        }
        /* Capacity stays 25 and pinned item was NEVER evicted */
        CHECK(Hist.Count == SHELL_CLIP_MAX_ITEMS);
        CHECK(Hist.Items[SHELL_CLIP_MAX_ITEMS - 1U].Id == FirstId && Hist.Items[SHELL_CLIP_MAX_ITEMS - 1U].Pinned == 1U);

        /* Deduplication promotes existing item to index 0 without growing count */
        DupId = ShellClipHistoryPush(&Hist, 1U, "pinned-secret");
        CHECK(DupId == FirstId && Hist.Items[0].Id == FirstId && Hist.Count == SHELL_CLIP_MAX_ITEMS);

        /* Clear unpinned keeps only the 1 pinned item */
        CHECK(ShellClipHistoryClearUnpinned(&Hist) == SHELL_CLIP_MAX_ITEMS - 1U);
        CHECK(Hist.Count == 1U && Hist.Items[0].Id == FirstId);
        CHECK(ShellClipHistoryDelete(&Hist, FirstId) == 1 && Hist.Count == 0U);
    }

    /* 4. UIA keyboard focus traversal & safe leaf removal with focus fallback */
    {
        UIA_TREE Tree;
        SHELL_RECT R = { 0, 0, 400, 300 };
        int32_t Root, Btn1, Btn2;

        UiaTreeInit(&Tree);
        Root = UiaTreeAddNode(&Tree, UIA_NO_NODE, 10U, UIA_CTRL_WINDOW, "Main", &R);
        Btn1 = UiaTreeAddNode(&Tree, Root, 11U, UIA_CTRL_BUTTON, "OK", &R);
        Btn2 = UiaTreeAddNode(&Tree, Root, 12U, UIA_CTRL_BUTTON, "Cancel", &R);
        CHECK(Root == 0 && Btn1 == 1 && Btn2 == 2);

        CHECK(UiaTreeSetFocus(&Tree, 10U) == 1);
        CHECK(UiaTreeMoveFocus(&Tree, 1) == Btn1);
        CHECK(UiaTreeMoveFocus(&Tree, 1) == Btn2);
        CHECK(UiaTreeMoveFocus(&Tree, -1) == Btn1);

        /* Cannot remove non-leaf root */
        CHECK(UiaTreeRemoveNode(&Tree, 10U) == 0);
        /* Removing focused Btn1 falls focus back to parent Root */
        CHECK(UiaTreeRemoveNode(&Tree, 11U) == 1);
        CHECK(Tree.FocusedIdx == Root && Tree.NodeCount == 2U);
        CHECK(UiaTreeFindByRuntimeId(&Tree, 11U) == UIA_NO_NODE);
    }

    if (Failures)
    {
        fprintf(stderr, "t_dpi_vdesktop_clip_uia: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
