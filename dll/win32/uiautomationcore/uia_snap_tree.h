/*
 * PROJECT:     LiberNT UI Automation & Modern Shell Geometry
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Windows 11 Snap Layout geometry engine & UIA provider node tree
 */

#ifndef LIBERNT_UIA_SNAP_TREE_H
#define LIBERNT_UIA_SNAP_TREE_H

#include <stdint.h>
#include <stddef.h>

#define SNAP_LAYOUT_HALVES          1U /* 50 / 50 */
#define SNAP_LAYOUT_ASYM_60_40      2U /* 60 / 40 */
#define SNAP_LAYOUT_THIRDS          3U /* 33 / 33 / 33 */
#define SNAP_LAYOUT_QUADRANTS       4U /* 2x2 grid */
#define SNAP_LAYOUT_THREE_LEFT_MAIN 5U /* 50 left, 25 top-right, 25 bottom-right */

#define UIA_MAX_TREE_NODES          64U
#define UIA_NO_NODE                 (-1)

#define UIA_CTRL_WINDOW             50032U
#define UIA_CTRL_PANE               50033U
#define UIA_CTRL_BUTTON             50000U
#define UIA_CTRL_EDIT               50004U
#define UIA_CTRL_TEXT               50020U

typedef struct _SHELL_RECT
{
    int32_t Left;
    int32_t Top;
    int32_t Right;
    int32_t Bottom;
} SHELL_RECT;

typedef struct _UIA_TREE_NODE
{
    uint32_t InUse;
    uint32_t RuntimeId;
    uint32_t ControlType;
    int32_t ParentIdx;
    int32_t FirstChild;
    int32_t NextSibling;
    SHELL_RECT Bounds;
    uint32_t Enabled;
    char Name[64];
} UIA_TREE_NODE;

typedef struct _UIA_TREE
{
    uint32_t NodeCount;
    int32_t RootIdx;
    int32_t FocusedIdx;
    UIA_TREE_NODE Nodes[UIA_MAX_TREE_NODES];
} UIA_TREE;

int ShellComputeSnapZoneRect(const SHELL_RECT *WorkArea, uint32_t Dpi,
                             uint32_t LayoutKind, uint32_t ZoneIndex,
                             SHELL_RECT *OutRect);

void UiaTreeInit(UIA_TREE *Tree);
int32_t UiaTreeAddNode(UIA_TREE *Tree, int32_t ParentIdx, uint32_t RuntimeId,
                       uint32_t ControlType, const char *Name, const SHELL_RECT *Bounds);
int32_t UiaTreeFindByRuntimeId(const UIA_TREE *Tree, uint32_t RuntimeId);
int32_t UiaTreeHitTestPoint(const UIA_TREE *Tree, int32_t X, int32_t Y);
int UiaTreeSetFocus(UIA_TREE *Tree, uint32_t RuntimeId);

#endif /* LIBERNT_UIA_SNAP_TREE_H */
