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

#ifdef __LIBERNT__

static uint32_t ClampDpi(uint32_t Dpi)
{
    if (Dpi < 96U)
        return 96U;
    if (Dpi > 480U)
        return 480U;
    return Dpi;
}

static int32_t MulDivRound(int32_t Value, uint32_t Num, uint32_t Den)
{
    int64_t Prod = (int64_t)Value * (int64_t)Num;
    if (Prod >= 0)
        return (int32_t)((Prod + (int64_t)(Den / 2U)) / (int64_t)Den);
    return (int32_t)((Prod - (int64_t)(Den / 2U)) / (int64_t)Den);
}

int ShellScaleRectForDpi(const SHELL_RECT *Rect, uint32_t FromDpi, uint32_t ToDpi, SHELL_RECT *OutRect)
{
    int32_t W, H, NewW, NewH;

    if (!Rect || !OutRect || Rect->Right <= Rect->Left || Rect->Bottom <= Rect->Top)
        return 0;

    FromDpi = ClampDpi(FromDpi);
    ToDpi = ClampDpi(ToDpi);
    W = Rect->Right - Rect->Left;
    H = Rect->Bottom - Rect->Top;
    NewW = MulDivRound(W, ToDpi, FromDpi);
    NewH = MulDivRound(H, ToDpi, FromDpi);
    if (NewW < 1) NewW = 1;
    if (NewH < 1) NewH = 1;

    OutRect->Left = Rect->Left;
    OutRect->Top = Rect->Top;
    OutRect->Right = Rect->Left + NewW;
    OutRect->Bottom = Rect->Top + NewH;
    return 1;
}

int ShellMapPointAcrossMonitors(const SHELL_RECT *SrcMon, uint32_t SrcDpi,
                                const SHELL_RECT *DstMon, uint32_t DstDpi,
                                int32_t X, int32_t Y, int32_t *OutX, int32_t *OutY)
{
    int32_t RelX, RelY;

    if (!SrcMon || !DstMon || !OutX || !OutY)
        return 0;
    if (SrcMon->Right <= SrcMon->Left || SrcMon->Bottom <= SrcMon->Top ||
        DstMon->Right <= DstMon->Left || DstMon->Bottom <= DstMon->Top)
        return 0;

    SrcDpi = ClampDpi(SrcDpi);
    DstDpi = ClampDpi(DstDpi);
    RelX = MulDivRound(X - SrcMon->Left, DstDpi, SrcDpi);
    RelY = MulDivRound(Y - SrcMon->Top, DstDpi, SrcDpi);

    *OutX = DstMon->Left + RelX;
    *OutY = DstMon->Top + RelY;
    if (*OutX < DstMon->Left) *OutX = DstMon->Left;
    if (*OutX >= DstMon->Right) *OutX = DstMon->Right - 1;
    if (*OutY < DstMon->Top) *OutY = DstMon->Top;
    if (*OutY >= DstMon->Bottom) *OutY = DstMon->Bottom - 1;
    return 1;
}

void ShellVDesktopInit(SHELL_VDESKTOP_MGR *Mgr)
{
    if (!Mgr)
        return;
    memset(Mgr, 0, sizeof(*Mgr));
    Mgr->NextDesktopId = 2U;
    Mgr->ActiveDesktopId = 1U;
    Mgr->DesktopCount = 1U;
    Mgr->Desktops[0].Active = 1U;
    Mgr->Desktops[0].DesktopId = 1U;
    memcpy(Mgr->Desktops[0].Name, "Desktop 1", 10U);
}

static int FindDesktopIndex(const SHELL_VDESKTOP_MGR *Mgr, uint32_t DesktopId)
{
    uint32_t i;
    if (!Mgr || DesktopId == 0U)
        return -1;
    for (i = 0; i < SHELL_MAX_VDESKTOPS; ++i)
    {
        if (Mgr->Desktops[i].Active && Mgr->Desktops[i].DesktopId == DesktopId)
            return (int)i;
    }
    return -1;
}

uint32_t ShellVDesktopCreate(SHELL_VDESKTOP_MGR *Mgr, const char *Name)
{
    uint32_t i;
    if (!Mgr || Mgr->DesktopCount >= SHELL_MAX_VDESKTOPS)
        return 0U;
    for (i = 0; i < SHELL_MAX_VDESKTOPS; ++i)
    {
        if (!Mgr->Desktops[i].Active)
        {
            uint32_t Id = Mgr->NextDesktopId++;
            Mgr->Desktops[i].Active = 1U;
            Mgr->Desktops[i].DesktopId = Id;
            if (Name && Name[0])
            {
                size_t Len = strlen(Name);
                if (Len >= sizeof(Mgr->Desktops[i].Name))
                    Len = sizeof(Mgr->Desktops[i].Name) - 1U;
                memcpy(Mgr->Desktops[i].Name, Name, Len);
                Mgr->Desktops[i].Name[Len] = '\0';
            }
            else
            {
                memcpy(Mgr->Desktops[i].Name, "Desktop", 8U);
            }
            Mgr->DesktopCount++;
            return Id;
        }
    }
    return 0U;
}

int ShellVDesktopRemove(SHELL_VDESKTOP_MGR *Mgr, uint32_t DesktopId)
{
    int Idx;
    uint32_t FallbackId = 0U;
    uint32_t i;

    if (!Mgr || Mgr->DesktopCount <= 1U)
        return 0;
    Idx = FindDesktopIndex(Mgr, DesktopId);
    if (Idx < 0)
        return 0;

    for (i = 0; i < SHELL_MAX_VDESKTOPS; ++i)
    {
        if (Mgr->Desktops[i].Active && Mgr->Desktops[i].DesktopId != DesktopId)
        {
            FallbackId = Mgr->Desktops[i].DesktopId;
            break;
        }
    }
    if (FallbackId == 0U)
        return 0;

    for (i = 0; i < SHELL_MAX_VDESKTOP_WINDOWS; ++i)
    {
        if (Mgr->Windows[i].InUse && Mgr->Windows[i].DesktopId == DesktopId)
            Mgr->Windows[i].DesktopId = FallbackId;
    }

    memset(&Mgr->Desktops[Idx], 0, sizeof(Mgr->Desktops[Idx]));
    Mgr->DesktopCount--;
    if (Mgr->ActiveDesktopId == DesktopId)
        Mgr->ActiveDesktopId = FallbackId;
    return 1;
}

int ShellVDesktopSwitch(SHELL_VDESKTOP_MGR *Mgr, uint32_t DesktopId)
{
    if (FindDesktopIndex(Mgr, DesktopId) < 0)
        return 0;
    Mgr->ActiveDesktopId = DesktopId;
    return 1;
}

int ShellVDesktopAttachWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, uint32_t DesktopId)
{
    uint32_t i;
    uint32_t FreeIdx = SHELL_MAX_VDESKTOP_WINDOWS;

    if (!Mgr || WindowId == 0U || FindDesktopIndex(Mgr, DesktopId) < 0)
        return 0;
    for (i = 0; i < SHELL_MAX_VDESKTOP_WINDOWS; ++i)
    {
        if (Mgr->Windows[i].InUse && Mgr->Windows[i].WindowId == WindowId)
        {
            Mgr->Windows[i].DesktopId = DesktopId;
            return 1;
        }
        if (!Mgr->Windows[i].InUse && FreeIdx == SHELL_MAX_VDESKTOP_WINDOWS)
            FreeIdx = i;
    }
    if (FreeIdx == SHELL_MAX_VDESKTOP_WINDOWS)
        return 0;
    Mgr->Windows[FreeIdx].InUse = 1U;
    Mgr->Windows[FreeIdx].WindowId = WindowId;
    Mgr->Windows[FreeIdx].DesktopId = DesktopId;
    Mgr->Windows[FreeIdx].Pinned = 0U;
    return 1;
}

int ShellVDesktopMoveWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, uint32_t TargetDesktopId)
{
    uint32_t i;
    if (!Mgr || WindowId == 0U || FindDesktopIndex(Mgr, TargetDesktopId) < 0)
        return 0;
    for (i = 0; i < SHELL_MAX_VDESKTOP_WINDOWS; ++i)
    {
        if (Mgr->Windows[i].InUse && Mgr->Windows[i].WindowId == WindowId)
        {
            Mgr->Windows[i].DesktopId = TargetDesktopId;
            return 1;
        }
    }
    return 0;
}

int ShellVDesktopPinWindow(SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId, int Pinned)
{
    uint32_t i;
    if (!Mgr || WindowId == 0U)
        return 0;
    for (i = 0; i < SHELL_MAX_VDESKTOP_WINDOWS; ++i)
    {
        if (Mgr->Windows[i].InUse && Mgr->Windows[i].WindowId == WindowId)
        {
            Mgr->Windows[i].Pinned = Pinned ? 1U : 0U;
            return 1;
        }
    }
    return 0;
}

int ShellVDesktopIsWindowVisible(const SHELL_VDESKTOP_MGR *Mgr, uint32_t WindowId)
{
    uint32_t i;
    if (!Mgr || WindowId == 0U)
        return 0;
    for (i = 0; i < SHELL_MAX_VDESKTOP_WINDOWS; ++i)
    {
        if (Mgr->Windows[i].InUse && Mgr->Windows[i].WindowId == WindowId)
            return (Mgr->Windows[i].Pinned || Mgr->Windows[i].DesktopId == Mgr->ActiveDesktopId) ? 1 : 0;
    }
    return 0;
}

void ShellClipHistoryInit(SHELL_CLIPBOARD_HISTORY *Hist)
{
    if (!Hist)
        return;
    memset(Hist, 0, sizeof(*Hist));
    Hist->NextId = 1U;
}

uint32_t ShellClipHistoryPush(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t Format, const char *Text)
{
    uint32_t i;
    size_t Len;
    char Norm[SHELL_CLIP_TEXT_MAX];
    SHELL_CLIP_ITEM NewItem;

    if (!Hist || !Text || !Text[0])
        return 0U;

    Len = strlen(Text);
    if (Len >= sizeof(Norm))
        Len = sizeof(Norm) - 1U;
    memcpy(Norm, Text, Len);
    Norm[Len] = '\0';

    /* Deduplicate: promote existing identical item to top (preserving pin state) */
    for (i = 0; i < Hist->Count; ++i)
    {
        if (Hist->Items[i].Format == Format && strcmp(Hist->Items[i].Text, Norm) == 0)
        {
            SHELL_CLIP_ITEM Existing = Hist->Items[i];
            if (i > 0U)
                memmove(&Hist->Items[1], &Hist->Items[0], i * sizeof(SHELL_CLIP_ITEM));
            Hist->Items[0] = Existing;
            return Existing.Id;
        }
    }

    if (Hist->Count >= SHELL_CLIP_MAX_ITEMS)
    {
        int EvictIdx = -1;
        for (i = Hist->Count; i-- > 0U;)
        {
            if (!Hist->Items[i].Pinned)
            {
                EvictIdx = (int)i;
                break;
            }
        }
        if (EvictIdx < 0)
            return 0U; /* All slots pinned */
        if ((uint32_t)EvictIdx + 1U < Hist->Count)
        {
            memmove(&Hist->Items[EvictIdx], &Hist->Items[EvictIdx + 1],
                    (Hist->Count - (uint32_t)EvictIdx - 1U) * sizeof(SHELL_CLIP_ITEM));
        }
        Hist->Count--;
    }

    memset(&NewItem, 0, sizeof(NewItem));
    NewItem.Id = Hist->NextId++;
    NewItem.Format = Format;
    NewItem.Pinned = 0U;
    memcpy(NewItem.Text, Norm, Len + 1U);

    if (Hist->Count > 0U)
        memmove(&Hist->Items[1], &Hist->Items[0], Hist->Count * sizeof(SHELL_CLIP_ITEM));
    Hist->Items[0] = NewItem;
    Hist->Count++;
    return NewItem.Id;
}

int ShellClipHistoryPin(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t ItemId, int Pinned)
{
    uint32_t i;
    if (!Hist || ItemId == 0U)
        return 0;
    for (i = 0; i < Hist->Count; ++i)
    {
        if (Hist->Items[i].Id == ItemId)
        {
            Hist->Items[i].Pinned = Pinned ? 1U : 0U;
            return 1;
        }
    }
    return 0;
}

int ShellClipHistoryDelete(SHELL_CLIPBOARD_HISTORY *Hist, uint32_t ItemId)
{
    uint32_t i;
    if (!Hist || ItemId == 0U)
        return 0;
    for (i = 0; i < Hist->Count; ++i)
    {
        if (Hist->Items[i].Id == ItemId)
        {
            if (i + 1U < Hist->Count)
                memmove(&Hist->Items[i], &Hist->Items[i + 1U], (Hist->Count - i - 1U) * sizeof(SHELL_CLIP_ITEM));
            Hist->Count--;
            memset(&Hist->Items[Hist->Count], 0, sizeof(SHELL_CLIP_ITEM));
            return 1;
        }
    }
    return 0;
}

uint32_t ShellClipHistoryClearUnpinned(SHELL_CLIPBOARD_HISTORY *Hist)
{
    uint32_t ReadIdx, WriteIdx = 0U, Removed = 0U;
    if (!Hist)
        return 0U;
    for (ReadIdx = 0; ReadIdx < Hist->Count; ++ReadIdx)
    {
        if (Hist->Items[ReadIdx].Pinned)
        {
            if (WriteIdx != ReadIdx)
                Hist->Items[WriteIdx] = Hist->Items[ReadIdx];
            WriteIdx++;
        }
        else
        {
            Removed++;
        }
    }
    if (WriteIdx < Hist->Count)
        memset(&Hist->Items[WriteIdx], 0, (Hist->Count - WriteIdx) * sizeof(SHELL_CLIP_ITEM));
    Hist->Count = WriteIdx;
    return Removed;
}

int32_t UiaTreeMoveFocus(UIA_TREE *Tree, int Direction)
{
    uint32_t Step;
    int32_t Cur;

    if (!Tree || Tree->NodeCount == 0U)
        return UIA_NO_NODE;
    Cur = (Tree->FocusedIdx >= 0 && (uint32_t)Tree->FocusedIdx < UIA_MAX_TREE_NODES) ? Tree->FocusedIdx : 0;

    for (Step = 1U; Step <= UIA_MAX_TREE_NODES; ++Step)
    {
        int32_t Cand;
        if (Direction >= 0)
            Cand = (int32_t)(((uint32_t)Cur + Step) % UIA_MAX_TREE_NODES);
        else
            Cand = (int32_t)(((uint32_t)Cur + UIA_MAX_TREE_NODES - (Step % UIA_MAX_TREE_NODES)) % UIA_MAX_TREE_NODES);
        if (Tree->Nodes[Cand].InUse && Tree->Nodes[Cand].Enabled)
        {
            Tree->FocusedIdx = Cand;
            return Cand;
        }
    }
    return UIA_NO_NODE;
}

int UiaTreeRemoveNode(UIA_TREE *Tree, uint32_t RuntimeId)
{
    int32_t Idx;
    int32_t ParentIdx;

    if (!Tree || RuntimeId == 0U)
        return 0;
    Idx = UiaTreeFindByRuntimeId(Tree, RuntimeId);
    if (Idx == UIA_NO_NODE || Idx == Tree->RootIdx)
        return 0;
    if (Tree->Nodes[Idx].FirstChild != UIA_NO_NODE)
        return 0; /* Refuse removing non-leaf to prevent dangling subtree */

    ParentIdx = Tree->Nodes[Idx].ParentIdx;
    if (ParentIdx != UIA_NO_NODE)
    {
        int32_t *Link = &Tree->Nodes[ParentIdx].FirstChild;
        while (*Link != UIA_NO_NODE)
        {
            if (*Link == Idx)
            {
                *Link = Tree->Nodes[Idx].NextSibling;
                break;
            }
            Link = &Tree->Nodes[*Link].NextSibling;
        }
    }

    if (Tree->FocusedIdx == Idx)
        Tree->FocusedIdx = ParentIdx;

    memset(&Tree->Nodes[Idx], 0, sizeof(Tree->Nodes[Idx]));
    Tree->Nodes[Idx].ParentIdx = UIA_NO_NODE;
    Tree->Nodes[Idx].FirstChild = UIA_NO_NODE;
    Tree->Nodes[Idx].NextSibling = UIA_NO_NODE;
    if (Tree->NodeCount > 0U)
        Tree->NodeCount--;
    return 1;
}

#endif /* __LIBERNT__ */
