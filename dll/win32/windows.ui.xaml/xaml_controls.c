/*
 * PROJECT:     LiberNT Windows.UI.Xaml (WinUI 3 Visual-Tree Controls)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room ItemsRepeater/ListView virtualization, TabView, NavigationView, and RichEditBox engines
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "xaml_controls.h"

#ifdef __LIBERNT__

/* ==================== 1. ItemsRepeater / ListView Virtualization ==================== */

static int32_t XamlVirtualMaxScroll(const XAML_VIRTUAL_LIST *List)
{
    int64_t TotalExtent = (int64_t)List->TotalItems * (int64_t)List->ItemExtent;
    int64_t MaxOff = TotalExtent - (int64_t)List->ViewportExtent;
    if (MaxOff <= 0)
        return 0;
    if (MaxOff > 0x7FFFFFFFLL)
        return 0x7FFFFFFF;
    return (int32_t)MaxOff;
}

static void XamlVirtualReconcile(XAML_VIRTUAL_LIST *List)
{
    uint32_t First, Last, Idx, S;
    int32_t Bottom;

    if (List->TotalItems == 0U)
    {
        for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
            List->Slots[S].Active = 0U;
        List->FirstVisible = 0U;
        List->LastVisible = 0U;
        List->RealizedCount = 0U;
        return;
    }

    First = (uint32_t)(List->ScrollOffset / List->ItemExtent);
    if (First >= List->TotalItems)
        First = List->TotalItems - 1U;
    Bottom = List->ScrollOffset + List->ViewportExtent - 1;
    if (Bottom < 0)
        Bottom = 0;
    Last = (uint32_t)(Bottom / List->ItemExtent);
    if (Last >= List->TotalItems)
        Last = List->TotalItems - 1U;
    if (Last >= First + XAML_VIRTUAL_MAX_REALIZED)
        Last = First + XAML_VIRTUAL_MAX_REALIZED - 1U;

    List->FirstVisible = First;
    List->LastVisible = Last;

    /* Pass 1: deactivate out-of-window slots into recycle pool */
    for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
    {
        if (List->Slots[S].Active)
        {
            if (List->Slots[S].ItemIndex < First || List->Slots[S].ItemIndex > Last)
            {
                List->Slots[S].Active = 0U;
                List->RecycleCount++;
            }
            else
            {
                List->Slots[S].ViewportY = (int32_t)((int64_t)List->Slots[S].ItemIndex * List->ItemExtent - List->ScrollOffset);
                List->Slots[S].Height = List->ItemExtent;
            }
        }
    }

    /* Pass 2: realize missing indices inside [First, Last] */
    for (Idx = First; Idx <= Last; Idx++)
    {
        int Found = 0;
        for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
        {
            if (List->Slots[S].Active && List->Slots[S].ItemIndex == Idx)
            {
                Found = 1;
                break;
            }
        }
        if (!Found)
        {
            for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
            {
                if (!List->Slots[S].Active)
                {
                    List->Slots[S].Active = 1U;
                    List->Slots[S].ItemIndex = Idx;
                    List->Slots[S].ViewportY = (int32_t)((int64_t)Idx * List->ItemExtent - List->ScrollOffset);
                    List->Slots[S].Height = List->ItemExtent;
                    break;
                }
            }
        }
    }

    List->RealizedCount = 0U;
    for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
    {
        if (List->Slots[S].Active)
            List->RealizedCount++;
    }
}

int XamlVirtualListInit(XAML_VIRTUAL_LIST *List, uint32_t TotalItems, int32_t ItemExtent, int32_t ViewportExtent)
{
    if (!List || ItemExtent <= 0 || ViewportExtent <= 0)
        return 0;
    memset(List, 0, sizeof(*List));
    List->TotalItems = TotalItems;
    List->ItemExtent = ItemExtent;
    List->ViewportExtent = ViewportExtent;
    List->ScrollOffset = 0;
    XamlVirtualReconcile(List);
    return 1;
}

int XamlVirtualListScrollTo(XAML_VIRTUAL_LIST *List, int32_t Offset)
{
    int32_t MaxScroll;
    if (!List || List->ItemExtent <= 0 || List->ViewportExtent <= 0)
        return 0;
    MaxScroll = XamlVirtualMaxScroll(List);
    if (Offset < 0)
        Offset = 0;
    if (Offset > MaxScroll)
        Offset = MaxScroll;
    List->ScrollOffset = Offset;
    XamlVirtualReconcile(List);
    return 1;
}

int32_t XamlVirtualListHitTest(const XAML_VIRTUAL_LIST *List, int32_t LocalY)
{
    uint32_t S;
    if (!List || LocalY < 0 || LocalY >= List->ViewportExtent)
        return -1;
    for (S = 0; S < XAML_VIRTUAL_MAX_REALIZED; S++)
    {
        if (List->Slots[S].Active)
        {
            int32_t Top = List->Slots[S].ViewportY;
            if (LocalY >= Top && LocalY < Top + List->Slots[S].Height)
                return (int32_t)List->Slots[S].ItemIndex;
        }
    }
    return -1;
}

/* ==================== 2. TabView ==================== */

void XamlTabViewInit(XAML_TAB_VIEW *View)
{
    if (!View)
        return;
    memset(View, 0, sizeof(*View));
    View->SelectedIndex = -1;
}

int32_t XamlTabViewAddTab(XAML_TAB_VIEW *View, uint32_t TabId, const char *Title, uint32_t IsClosable)
{
    int32_t Idx;
    size_t Len;
    if (!View || !Title || View->Count >= XAML_TAB_MAX_ITEMS)
        return -1;
    Idx = (int32_t)View->Count++;
    View->Tabs[Idx].TabId = TabId;
    View->Tabs[Idx].IsClosable = IsClosable ? 1U : 0U;
    Len = strlen(Title);
    if (Len >= XAML_TAB_TITLE_MAX)
        Len = XAML_TAB_TITLE_MAX - 1U;
    memcpy(View->Tabs[Idx].Title, Title, Len);
    View->Tabs[Idx].Title[Len] = '\0';
    if (View->SelectedIndex < 0)
        View->SelectedIndex = Idx;
    return Idx;
}

int XamlTabViewSelect(XAML_TAB_VIEW *View, int32_t Index)
{
    if (!View || Index < 0 || (uint32_t)Index >= View->Count)
        return 0;
    View->SelectedIndex = Index;
    return 1;
}

int XamlTabViewClose(XAML_TAB_VIEW *View, int32_t Index)
{
    uint32_t I;
    if (!View || Index < 0 || (uint32_t)Index >= View->Count)
        return 0;
    if (!View->Tabs[Index].IsClosable)
        return 0;
    for (I = (uint32_t)Index; I + 1U < View->Count; I++)
        View->Tabs[I] = View->Tabs[I + 1U];
    View->Count--;
    if (View->Count == 0U)
    {
        View->SelectedIndex = -1;
    }
    else if (View->SelectedIndex > Index)
    {
        View->SelectedIndex--;
    }
    else if (View->SelectedIndex >= (int32_t)View->Count)
    {
        View->SelectedIndex = (int32_t)View->Count - 1;
    }
    return 1;
}

int XamlTabViewReorder(XAML_TAB_VIEW *View, int32_t FromIdx, int32_t ToIdx)
{
    XAML_TAB_ITEM Moved;
    int32_t I;
    if (!View || FromIdx < 0 || ToIdx < 0 ||
        (uint32_t)FromIdx >= View->Count || (uint32_t)ToIdx >= View->Count)
        return 0;
    if (FromIdx == ToIdx)
        return 1;
    Moved = View->Tabs[FromIdx];
    if (FromIdx < ToIdx)
    {
        for (I = FromIdx; I < ToIdx; I++)
            View->Tabs[I] = View->Tabs[I + 1];
        if (View->SelectedIndex == FromIdx)
            View->SelectedIndex = ToIdx;
        else if (View->SelectedIndex > FromIdx && View->SelectedIndex <= ToIdx)
            View->SelectedIndex--;
    }
    else
    {
        for (I = FromIdx; I > ToIdx; I--)
            View->Tabs[I] = View->Tabs[I - 1];
        if (View->SelectedIndex == FromIdx)
            View->SelectedIndex = ToIdx;
        else if (View->SelectedIndex >= ToIdx && View->SelectedIndex < FromIdx)
            View->SelectedIndex++;
    }
    View->Tabs[ToIdx] = Moved;
    return 1;
}

/* ==================== 3. NavigationView ==================== */

void XamlNavViewInit(XAML_NAV_VIEW *Nav, uint32_t RequestedMode)
{
    if (!Nav)
        return;
    memset(Nav, 0, sizeof(*Nav));
    Nav->RequestedMode = (RequestedMode <= XAML_NAV_MODE_TOP) ? RequestedMode : XAML_NAV_MODE_AUTO;
    Nav->EffectiveMode = (Nav->RequestedMode == XAML_NAV_MODE_AUTO) ? XAML_NAV_MODE_EXPANDED : Nav->RequestedMode;
    Nav->IsPaneOpen = (Nav->EffectiveMode == XAML_NAV_MODE_EXPANDED) ? 1U : 0U;
    Nav->PaneWidth = (Nav->EffectiveMode == XAML_NAV_MODE_EXPANDED) ? 320 :
                     ((Nav->EffectiveMode == XAML_NAV_MODE_COMPACT) ? 48 : 0);
}

int XamlNavViewUpdateWidth(XAML_NAV_VIEW *Nav, int32_t WindowWidth)
{
    uint32_t Mode;
    if (!Nav || WindowWidth <= 0)
        return 0;
    if (Nav->RequestedMode == XAML_NAV_MODE_AUTO)
    {
        if (WindowWidth >= XAML_NAV_EXPANDED_THRESHOLD)
            Mode = XAML_NAV_MODE_EXPANDED;
        else if (WindowWidth >= XAML_NAV_COMPACT_THRESHOLD)
            Mode = XAML_NAV_MODE_COMPACT;
        else
            Mode = XAML_NAV_MODE_MINIMAL;
    }
    else
    {
        Mode = Nav->RequestedMode;
    }
    Nav->EffectiveMode = Mode;
    if (Mode == XAML_NAV_MODE_EXPANDED)
    {
        Nav->IsPaneOpen = 1U;
        Nav->PaneWidth = 320;
    }
    else if (Mode == XAML_NAV_MODE_COMPACT)
    {
        Nav->IsPaneOpen = 0U;
        Nav->PaneWidth = 48;
    }
    else
    {
        Nav->IsPaneOpen = 0U;
        Nav->PaneWidth = 0;
    }
    return 1;
}

int XamlNavViewSetPaneOpen(XAML_NAV_VIEW *Nav, uint32_t Open)
{
    if (!Nav)
        return 0;
    if (Nav->EffectiveMode == XAML_NAV_MODE_TOP)
    {
        Nav->IsPaneOpen = 0U;
        Nav->PaneWidth = 0;
        return 1;
    }
    Nav->IsPaneOpen = Open ? 1U : 0U;
    if (Nav->IsPaneOpen)
        Nav->PaneWidth = 320;
    else
        Nav->PaneWidth = (Nav->EffectiveMode == XAML_NAV_MODE_COMPACT) ? 48 : 0;
    return 1;
}

int XamlNavViewNavigate(XAML_NAV_VIEW *Nav, uint32_t ItemId)
{
    uint32_t I;
    if (!Nav || ItemId == 0U)
        return 0;
    if (Nav->SelectedItemId != 0U && Nav->SelectedItemId != ItemId)
    {
        if (Nav->BackCount >= XAML_NAV_MAX_BACK)
        {
            for (I = 0; I + 1U < XAML_NAV_MAX_BACK; I++)
                Nav->BackStack[I] = Nav->BackStack[I + 1U];
            Nav->BackCount = XAML_NAV_MAX_BACK - 1U;
        }
        Nav->BackStack[Nav->BackCount++] = Nav->SelectedItemId;
    }
    Nav->SelectedItemId = ItemId;
    return 1;
}

int XamlNavViewGoBack(XAML_NAV_VIEW *Nav)
{
    if (!Nav || Nav->BackCount == 0U)
        return 0;
    Nav->SelectedItemId = Nav->BackStack[--Nav->BackCount];
    return 1;
}

/* ==================== 4. RichEditBox ==================== */

static void XamlRichPushUndo(XAML_RICH_EDIT *Edit)
{
    uint32_t I;
    if (Edit->UndoCount >= XAML_RICH_MAX_UNDO)
    {
        for (I = 0; I + 1U < XAML_RICH_MAX_UNDO; I++)
            Edit->UndoStack[I] = Edit->UndoStack[I + 1U];
        Edit->UndoCount = XAML_RICH_MAX_UNDO - 1U;
    }
    Edit->UndoStack[Edit->UndoCount++] = Edit->Current;
    Edit->RedoCount = 0U;
}

static void XamlRichAdjustSpansDelete(XAML_RICH_SNAPSHOT *Snap, uint32_t DelStart, uint32_t DelLen)
{
    uint32_t DelEnd = DelStart + DelLen;
    uint32_t Out = 0U, I;

    for (I = 0; I < Snap->SpanCount; I++)
    {
        XAML_TEXT_SPAN Sp = Snap->Spans[I];
        uint32_t SpEnd = Sp.Start + Sp.Length;

        if (SpEnd <= DelStart)
        {
            Snap->Spans[Out++] = Sp;
        }
        else if (Sp.Start >= DelEnd)
        {
            Sp.Start -= DelLen;
            Snap->Spans[Out++] = Sp;
        }
        else
        {
            uint32_t LeftLen = (Sp.Start < DelStart) ? (DelStart - Sp.Start) : 0U;
            uint32_t RightLen = (SpEnd > DelEnd) ? (SpEnd - DelEnd) : 0U;
            if (LeftLen + RightLen > 0U)
            {
                Sp.Start = (Sp.Start < DelStart) ? Sp.Start : DelStart;
                Sp.Length = LeftLen + RightLen;
                Snap->Spans[Out++] = Sp;
            }
        }
    }
    Snap->SpanCount = Out;
}

static void XamlRichAdjustSpansInsert(XAML_RICH_SNAPSHOT *Snap, uint32_t Pos, uint32_t InsLen)
{
    uint32_t I;
    for (I = 0; I < Snap->SpanCount; I++)
    {
        XAML_TEXT_SPAN *Sp = &Snap->Spans[I];
        if (Sp->Start >= Pos)
            Sp->Start += InsLen;
        else if (Sp->Start + Sp->Length > Pos)
            Sp->Length += InsLen;
    }
}

void XamlRichEditInit(XAML_RICH_EDIT *Edit)
{
    if (!Edit)
        return;
    memset(Edit, 0, sizeof(*Edit));
}

int XamlRichEditSelect(XAML_RICH_EDIT *Edit, uint32_t Start, uint32_t End)
{
    if (!Edit)
        return 0;
    if (Start > Edit->Current.TextLen)
        Start = Edit->Current.TextLen;
    if (End > Edit->Current.TextLen)
        End = Edit->Current.TextLen;
    if (Start > End)
    {
        uint32_t Tmp = Start;
        Start = End;
        End = Tmp;
    }
    Edit->Current.SelStart = Start;
    Edit->Current.SelEnd = End;
    return 1;
}

int XamlRichEditInsert(XAML_RICH_EDIT *Edit, const char *Text)
{
    size_t InsLen;
    uint32_t SelStart, SelEnd, DelLen, NewLen;

    if (!Edit || !Text)
        return 0;
    InsLen = strlen(Text);
    SelStart = Edit->Current.SelStart;
    SelEnd = Edit->Current.SelEnd;
    DelLen = SelEnd - SelStart;
    if (Edit->Current.TextLen - DelLen + InsLen >= XAML_RICH_MAX_TEXT)
        return 0;

    XamlRichPushUndo(Edit);
    if (DelLen > 0U)
    {
        memmove(Edit->Current.Text + SelStart,
                Edit->Current.Text + SelEnd,
                (size_t)(Edit->Current.TextLen - SelEnd + 1U));
        Edit->Current.TextLen -= DelLen;
        XamlRichAdjustSpansDelete(&Edit->Current, SelStart, DelLen);
    }
    if (InsLen > 0U)
    {
        memmove(Edit->Current.Text + SelStart + InsLen,
                Edit->Current.Text + SelStart,
                (size_t)(Edit->Current.TextLen - SelStart + 1U));
        memcpy(Edit->Current.Text + SelStart, Text, InsLen);
        NewLen = Edit->Current.TextLen + (uint32_t)InsLen;
        Edit->Current.TextLen = NewLen;
        Edit->Current.Text[NewLen] = '\0';
        XamlRichAdjustSpansInsert(&Edit->Current, SelStart, (uint32_t)InsLen);
    }
    Edit->Current.SelStart = SelStart + (uint32_t)InsLen;
    Edit->Current.SelEnd = Edit->Current.SelStart;
    return 1;
}

int XamlRichEditDeleteSelection(XAML_RICH_EDIT *Edit)
{
    uint32_t SelStart, SelEnd, DelLen;
    if (!Edit)
        return 0;
    SelStart = Edit->Current.SelStart;
    SelEnd = Edit->Current.SelEnd;
    if (SelStart == SelEnd)
    {
        if (SelStart == 0U)
            return 0;
        SelStart--;
    }
    DelLen = SelEnd - SelStart;
    XamlRichPushUndo(Edit);
    memmove(Edit->Current.Text + SelStart,
            Edit->Current.Text + SelEnd,
            (size_t)(Edit->Current.TextLen - SelEnd + 1U));
    Edit->Current.TextLen -= DelLen;
    Edit->Current.SelStart = SelStart;
    Edit->Current.SelEnd = SelStart;
    XamlRichAdjustSpansDelete(&Edit->Current, SelStart, DelLen);
    return 1;
}

int XamlRichEditApplyFormat(XAML_RICH_EDIT *Edit, uint32_t Flags, uint32_t ColorArgb)
{
    uint32_t Len;
    if (!Edit)
        return 0;
    Len = Edit->Current.SelEnd - Edit->Current.SelStart;
    if (Len == 0U || Edit->Current.SpanCount >= XAML_RICH_MAX_SPANS)
        return 0;
    XamlRichPushUndo(Edit);
    Edit->Current.Spans[Edit->Current.SpanCount].Start = Edit->Current.SelStart;
    Edit->Current.Spans[Edit->Current.SpanCount].Length = Len;
    Edit->Current.Spans[Edit->Current.SpanCount].Flags = Flags;
    Edit->Current.Spans[Edit->Current.SpanCount].ColorArgb = ColorArgb;
    Edit->Current.SpanCount++;
    return 1;
}

int XamlRichEditUndo(XAML_RICH_EDIT *Edit)
{
    if (!Edit || Edit->UndoCount == 0U)
        return 0;
    if (Edit->RedoCount < XAML_RICH_MAX_UNDO)
        Edit->RedoStack[Edit->RedoCount++] = Edit->Current;
    Edit->Current = Edit->UndoStack[--Edit->UndoCount];
    return 1;
}

int XamlRichEditRedo(XAML_RICH_EDIT *Edit)
{
    if (!Edit || Edit->RedoCount == 0U)
        return 0;
    if (Edit->UndoCount < XAML_RICH_MAX_UNDO)
        Edit->UndoStack[Edit->UndoCount++] = Edit->Current;
    Edit->Current = Edit->RedoStack[--Edit->RedoCount];
    return 1;
}

#endif /* __LIBERNT__ */
