/*
 * PROJECT:     LiberNT UI Automation & Modern Shell Geometry
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Windows 11 Snap Layout geometry engine & UIA provider node tree
 */

#include <string.h>
#include "uia_snap_tree.h"

int ShellComputeSnapZoneRect(const SHELL_RECT *WorkArea, uint32_t Dpi,
                             uint32_t LayoutKind, uint32_t ZoneIndex,
                             SHELL_RECT *OutRect)
{
    int32_t W, H, Gap, HalfW, HalfH;

    if (!WorkArea || !OutRect ||
        WorkArea->Right <= WorkArea->Left || WorkArea->Bottom <= WorkArea->Top)
        return 0;

    if (Dpi < 96U)
        Dpi = 96U;

    W = WorkArea->Right - WorkArea->Left;
    H = WorkArea->Bottom - WorkArea->Top;
    Gap = (int32_t)(((int64_t)8 * (int64_t)Dpi + 48LL) / 96LL);
    if (Gap * 4 >= W || Gap * 4 >= H)
        Gap = 0;

    HalfW = (W - Gap) / 2;
    HalfH = (H - Gap) / 2;

    switch (LayoutKind)
    {
        case SNAP_LAYOUT_HALVES:
            if (ZoneIndex == 0U)
            {
                OutRect->Left = WorkArea->Left;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Left + HalfW;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            if (ZoneIndex == 1U)
            {
                OutRect->Left = WorkArea->Left + HalfW + Gap;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Right;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            return 0;

        case SNAP_LAYOUT_ASYM_60_40:
        {
            int32_t LeftW = ((W - Gap) * 60) / 100;
            if (ZoneIndex == 0U)
            {
                OutRect->Left = WorkArea->Left;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Left + LeftW;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            if (ZoneIndex == 1U)
            {
                OutRect->Left = WorkArea->Left + LeftW + Gap;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Right;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            return 0;
        }

        case SNAP_LAYOUT_THIRDS:
        {
            int32_t ThirdW = (W - 2 * Gap) / 3;
            if (ZoneIndex >= 3U)
                return 0;
            OutRect->Top = WorkArea->Top;
            OutRect->Bottom = WorkArea->Bottom;
            OutRect->Left = WorkArea->Left + (int32_t)ZoneIndex * (ThirdW + Gap);
            OutRect->Right = (ZoneIndex == 2U) ? WorkArea->Right : (OutRect->Left + ThirdW);
            return 1;
        }

        case SNAP_LAYOUT_QUADRANTS:
            if (ZoneIndex >= 4U)
                return 0;
            OutRect->Left = (ZoneIndex & 1U) ? (WorkArea->Left + HalfW + Gap) : WorkArea->Left;
            OutRect->Right = (ZoneIndex & 1U) ? WorkArea->Right : (WorkArea->Left + HalfW);
            OutRect->Top = (ZoneIndex >= 2U) ? (WorkArea->Top + HalfH + Gap) : WorkArea->Top;
            OutRect->Bottom = (ZoneIndex >= 2U) ? WorkArea->Bottom : (WorkArea->Top + HalfH);
            return 1;

        case SNAP_LAYOUT_THREE_LEFT_MAIN:
            if (ZoneIndex == 0U)
            {
                OutRect->Left = WorkArea->Left;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Left + HalfW;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            if (ZoneIndex == 1U)
            {
                OutRect->Left = WorkArea->Left + HalfW + Gap;
                OutRect->Top = WorkArea->Top;
                OutRect->Right = WorkArea->Right;
                OutRect->Bottom = WorkArea->Top + HalfH;
                return 1;
            }
            if (ZoneIndex == 2U)
            {
                OutRect->Left = WorkArea->Left + HalfW + Gap;
                OutRect->Top = WorkArea->Top + HalfH + Gap;
                OutRect->Right = WorkArea->Right;
                OutRect->Bottom = WorkArea->Bottom;
                return 1;
            }
            return 0;

        default:
            return 0;
    }
}

void UiaTreeInit(UIA_TREE *Tree)
{
    if (!Tree)
        return;
    memset(Tree, 0, sizeof(*Tree));
    Tree->RootIdx = UIA_NO_NODE;
    Tree->FocusedIdx = UIA_NO_NODE;
}

int32_t UiaTreeAddNode(UIA_TREE *Tree, int32_t ParentIdx, uint32_t RuntimeId,
                       uint32_t ControlType, const char *Name, const SHELL_RECT *Bounds)
{
    int32_t Idx;
    UIA_TREE_NODE *N;

    if (!Tree || RuntimeId == 0U || Tree->NodeCount >= UIA_MAX_TREE_NODES || !Bounds)
        return UIA_NO_NODE;
    if (ParentIdx != UIA_NO_NODE &&
        (ParentIdx < 0 || (uint32_t)ParentIdx >= Tree->NodeCount || !Tree->Nodes[ParentIdx].InUse))
        return UIA_NO_NODE;
    if (UiaTreeFindByRuntimeId(Tree, RuntimeId) != UIA_NO_NODE)
        return UIA_NO_NODE;

    Idx = (int32_t)Tree->NodeCount++;
    N = &Tree->Nodes[Idx];
    memset(N, 0, sizeof(*N));
    N->InUse = 1U;
    N->RuntimeId = RuntimeId;
    N->ControlType = ControlType;
    N->ParentIdx = ParentIdx;
    N->FirstChild = UIA_NO_NODE;
    N->NextSibling = UIA_NO_NODE;
    N->Bounds = *Bounds;
    N->Enabled = 1U;
    if (Name)
    {
        size_t Len = strlen(Name);
        if (Len >= sizeof(N->Name))
            Len = sizeof(N->Name) - 1U;
        memcpy(N->Name, Name, Len);
    }

    if (ParentIdx == UIA_NO_NODE)
    {
        if (Tree->RootIdx == UIA_NO_NODE)
            Tree->RootIdx = Idx;
    }
    else
    {
        int32_t Cur = Tree->Nodes[ParentIdx].FirstChild;
        if (Cur == UIA_NO_NODE)
        {
            Tree->Nodes[ParentIdx].FirstChild = Idx;
        }
        else
        {
            while (Tree->Nodes[Cur].NextSibling != UIA_NO_NODE)
                Cur = Tree->Nodes[Cur].NextSibling;
            Tree->Nodes[Cur].NextSibling = Idx;
        }
    }
    return Idx;
}

int32_t UiaTreeFindByRuntimeId(const UIA_TREE *Tree, uint32_t RuntimeId)
{
    uint32_t i;
    if (!Tree || RuntimeId == 0U)
        return UIA_NO_NODE;
    for (i = 0; i < Tree->NodeCount; ++i)
    {
        if (Tree->Nodes[i].InUse && Tree->Nodes[i].RuntimeId == RuntimeId)
            return (int32_t)i;
    }
    return UIA_NO_NODE;
}

static int32_t UiaHitTestRec(const UIA_TREE *Tree, int32_t Idx, int32_t X, int32_t Y, uint32_t Depth)
{
    const UIA_TREE_NODE *N;
    int32_t Child, Best = UIA_NO_NODE;

    if (!Tree || Idx < 0 || (uint32_t)Idx >= Tree->NodeCount || Depth > UIA_MAX_TREE_NODES)
        return UIA_NO_NODE;
    N = &Tree->Nodes[Idx];
    if (!N->Enabled)
        return UIA_NO_NODE;
    if (X < N->Bounds.Left || X >= N->Bounds.Right || Y < N->Bounds.Top || Y >= N->Bounds.Bottom)
        return UIA_NO_NODE;

    Child = N->FirstChild;
    while (Child != UIA_NO_NODE)
    {
        int32_t Hit = UiaHitTestRec(Tree, Child, X, Y, Depth + 1U);
        if (Hit != UIA_NO_NODE)
            Best = Hit;
        Child = Tree->Nodes[Child].NextSibling;
    }
    return (Best != UIA_NO_NODE) ? Best : Idx;
}

int32_t UiaTreeHitTestPoint(const UIA_TREE *Tree, int32_t X, int32_t Y)
{
    if (!Tree || Tree->RootIdx == UIA_NO_NODE)
        return UIA_NO_NODE;
    return UiaHitTestRec(Tree, Tree->RootIdx, X, Y, 0U);
}

int UiaTreeSetFocus(UIA_TREE *Tree, uint32_t RuntimeId)
{
    int32_t Idx = UiaTreeFindByRuntimeId(Tree, RuntimeId);
    if (Idx == UIA_NO_NODE || !Tree->Nodes[Idx].Enabled)
        return 0;
    Tree->FocusedIdx = Idx;
    return 1;
}
