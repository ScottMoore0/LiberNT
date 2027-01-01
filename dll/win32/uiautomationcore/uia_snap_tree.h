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


#ifdef __LIBERNT__

#define UIA_PAT_INVOKE              0x0001U
#define UIA_PAT_TOGGLE              0x0002U
#define UIA_PAT_VALUE               0x0004U
#define UIA_PAT_EXPAND_COLLAPSE     0x0008U

#define SHELL_MAX_VDESKTOPS         16U
#define SHELL_MAX_VDESKTOP_WINDOWS  64U
#define SHELL_CLIP_MAX_ITEMS        25U
#define SHELL_CLIP_TEXT_MAX         128U

typedef struct _SHELL_VDESKTOP
{
    uint32_t Active;
    uint32_t DesktopId;
    char     Name[32];
} SHELL_VDESKTOP;

typedef struct _SHELL_VDESKTOP_WINDOW
{
    uint32_t InUse;
    uint32_t WindowId;
    uint32_t DesktopId;
    uint32_t Pinned;
} SHELL_VDESKTOP_WINDOW;

typedef struct _SHELL_VDESKTOP_MGR
{
    uint32_t NextDesktopId;
    uint32_t ActiveDesktopId;
    uint32_t DesktopCount;
    SHELL_VDESKTOP Desktops[SHELL_MAX_VDESKTOPS];
    SHELL_VDESKTOP_WINDOW Windows[SHELL_MAX_VDESKTOP_WINDOWS];
} SHELL_VDESKTOP_MGR;

typedef struct _SHELL_CLIP_ITEM
{
    uint32_t Id;
    uint32_t Format;
    uint32_t Pinned;
    char     Text[SHELL_CLIP_TEXT_MAX];
} SHELL_CLIP_ITEM;

typedef struct _SHELL_CLIPBOARD_HISTORY
{
    uint32_t NextId;
    uint32_t Count;
    SHELL_CLIP_ITEM Items[SHELL_CLIP_MAX_ITEMS];
} SHELL_CLIPBOARD_HISTORY;

/* Per-Monitor DPI v2 scaling */
int ShellScaleRectForDpi(const SHELL_RECT *Rect, uint32_t FromDpi, uint32_t ToDpi, SHELL_RECT *OutRect);
int ShellMapPointAcrossMonitors(const SHELL_RECT *SrcMon, uint32_t SrcDpi,
                                const SHELL_RECT *DstMon, uint32_t DstDpi,
                                int32_t X, int32_t Y, int32_t *OutX, int32_t *OutY);

/* Virtual Desktops */
void ShellVDesktopInit(SHELL_VDESKTOP_MGR *Mgr);
uint32_t ShellVDesktopCreate(SHELL_VDESKTOP_MGR *Mgr, const char *Name);
int ShellVDesktopRemove(SHELL_VDESKTOP_MGR *Mgr, uint32_t DesktopId);
int ShellVDesktopSwitch(SHELL_VDESKTOP_MGR *Mgr, uint32_t DesktopId);
int ShellVDesktopAttachWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, uint32_t DesktopId);
int ShellVDesktopMoveWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, uint32_t TargetDesktopId);
int ShellVDesktopPinWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, int Pinned);
int ShellVDesktopIsWindowVisible(const SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId);

/* Clipboard History (Win+V) */
void ShellClipHistoryInit(SHELL_CLIPBOARD_HISTORY *Hist);
uint32_t ShellClipHistoryPush(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t Format, const char *Text);
int ShellClipHistoryPin(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t ItemId, int Pinned);
int ShellClipHistoryDelete(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t ItemId);
uint32_t ShellClipHistoryClearUnpinned(SHELL_CLIPBOARD_HISTORY *Hist);

/* UIA traversal & node removal */
int32_t UiaTreeMoveFocus(UIA_TREE *Tree, int Direction);
int UiaTreeRemoveNode(UIA_TREE *Tree, uint32_t RuntimeId);

#endif /* __LIBERNT__ */

#endif /* LIBERNT_UIA_SNAP_TREE_H */
