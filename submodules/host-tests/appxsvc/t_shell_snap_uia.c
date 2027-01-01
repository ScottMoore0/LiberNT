/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Windows 11 Snap Layout geometry & UI Automation provider node tree tests
 */

#include <hostcheck.h>
#include "../../dll/win32/uiautomationcore/uia_snap_tree.c"

int main(void)
{
    SHELL_RECT Work = { 0, 0, 1920, 1040 };
    SHELL_RECT Z0, Z1, Z2, Z3;
    UIA_TREE Tree;
    int32_t WinIdx, BtnIdx;

    /* 50/50 halves at 150% DPI (144 -> 12px gap) */
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 144U, SNAP_LAYOUT_HALVES, 0U, &Z0) == 1);
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 144U, SNAP_LAYOUT_HALVES, 1U, &Z1) == 1);
    HOST_CHECK(Z0.Left == 0 && Z1.Right == 1920 && (Z1.Left - Z0.Right) == 12);

    /* Thirds at 96 DPI (8px gap) */
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 96U, SNAP_LAYOUT_THIRDS, 0U, &Z0) == 1);
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 96U, SNAP_LAYOUT_THIRDS, 1U, &Z1) == 1);
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 96U, SNAP_LAYOUT_THIRDS, 2U, &Z2) == 1);
    HOST_CHECK(Z0.Left == 0 && Z2.Right == 1920 && Z1.Left > Z0.Right && Z2.Left > Z1.Right);

    /* 2x2 quadrants */
    HOST_CHECK(ShellComputeSnapZoneRect(&Work, 96U, SNAP_LAYOUT_QUADRANTS, 3U, &Z3) == 1);
    HOST_CHECK(Z3.Right == 1920 && Z3.Bottom == 1040 && Z3.Left > 900 && Z3.Top > 500);

    /* UIA tree hit-testing & focus */
    UiaTreeInit(&Tree);
    WinIdx = UiaTreeAddNode(&Tree, UIA_NO_NODE, 100U, UIA_CTRL_WINDOW, "MainWindow", &Work);
    BtnIdx = UiaTreeAddNode(&Tree, WinIdx, 101U, UIA_CTRL_BUTTON, "OK", &Z3);
    HOST_CHECK(WinIdx == 0 && BtnIdx == 1);
    HOST_CHECK(UiaTreeHitTestPoint(&Tree, 1500, 800) == BtnIdx);
    HOST_CHECK(UiaTreeHitTestPoint(&Tree, 100, 100) == WinIdx);
    HOST_CHECK(UiaTreeSetFocus(&Tree, 101U) == 1 && Tree.FocusedIdx == BtnIdx);

    HOST_CHECK_DONE();
}
