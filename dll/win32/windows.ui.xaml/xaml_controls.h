/*
 * PROJECT:     LiberNT Windows.UI.Xaml (WinUI 3 Visual-Tree Controls)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room ItemsRepeater/ListView virtualization, TabView, NavigationView, and RichEditBox engines
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_XAML_CONTROLS_H
#define LIBERNT_XAML_CONTROLS_H

#include <stdint.h>
#include <stddef.h>

#ifdef __LIBERNT__

/* ---- 1. ItemsRepeater / ListView Virtualization ---- */
#define XAML_VIRTUAL_MAX_REALIZED 32U

typedef struct _XAML_REALIZED_SLOT
{
    uint32_t Active;
    uint32_t ItemIndex;
    int32_t ViewportY;
    int32_t Height;
} XAML_REALIZED_SLOT;

typedef struct _XAML_VIRTUAL_LIST
{
    uint32_t TotalItems;
    int32_t ItemExtent;
    int32_t ViewportExtent;
    int32_t ScrollOffset;
    uint32_t FirstVisible;
    uint32_t LastVisible;
    uint32_t RealizedCount;
    uint32_t RecycleCount;
    XAML_REALIZED_SLOT Slots[XAML_VIRTUAL_MAX_REALIZED];
} XAML_VIRTUAL_LIST;

int XamlVirtualListInit(XAML_VIRTUAL_LIST *List, uint32_t TotalItems, int32_t ItemExtent, int32_t ViewportExtent);
int XamlVirtualListScrollTo(XAML_VIRTUAL_LIST *List, int32_t Offset);
int32_t XamlVirtualListHitTest(const XAML_VIRTUAL_LIST *List, int32_t LocalY);

/* ---- 2. TabView ---- */
#define XAML_TAB_MAX_ITEMS 32U
#define XAML_TAB_TITLE_MAX 64U

typedef struct _XAML_TAB_ITEM
{
    uint32_t TabId;
    uint32_t IsClosable;
    char Title[XAML_TAB_TITLE_MAX];
} XAML_TAB_ITEM;

typedef struct _XAML_TAB_VIEW
{
    uint32_t Count;
    int32_t SelectedIndex;
    XAML_TAB_ITEM Tabs[XAML_TAB_MAX_ITEMS];
} XAML_TAB_VIEW;

void XamlTabViewInit(XAML_TAB_VIEW *View);
int32_t XamlTabViewAddTab(XAML_TAB_VIEW *View, uint32_t TabId, const char *Title, uint32_t IsClosable);
int XamlTabViewSelect(XAML_TAB_VIEW *View, int32_t Index);
int XamlTabViewClose(XAML_TAB_VIEW *View, int32_t Index);
int XamlTabViewReorder(XAML_TAB_VIEW *View, int32_t FromIdx, int32_t ToIdx);

/* ---- 3. NavigationView ---- */
#define XAML_NAV_MODE_AUTO      0U
#define XAML_NAV_MODE_MINIMAL   1U
#define XAML_NAV_MODE_COMPACT   2U
#define XAML_NAV_MODE_EXPANDED  3U
#define XAML_NAV_MODE_TOP       4U

#define XAML_NAV_COMPACT_THRESHOLD  641
#define XAML_NAV_EXPANDED_THRESHOLD 1008
#define XAML_NAV_MAX_BACK           16U

typedef struct _XAML_NAV_VIEW
{
    uint32_t RequestedMode;
    uint32_t EffectiveMode;
    uint32_t IsPaneOpen;
    int32_t PaneWidth;
    uint32_t SelectedItemId;
    uint32_t BackCount;
    uint32_t BackStack[XAML_NAV_MAX_BACK];
} XAML_NAV_VIEW;

void XamlNavViewInit(XAML_NAV_VIEW *Nav, uint32_t RequestedMode);
int XamlNavViewUpdateWidth(XAML_NAV_VIEW *Nav, int32_t WindowWidth);
int XamlNavViewSetPaneOpen(XAML_NAV_VIEW *Nav, uint32_t Open);
int XamlNavViewNavigate(XAML_NAV_VIEW *Nav, uint32_t ItemId);
int XamlNavViewGoBack(XAML_NAV_VIEW *Nav);

/* ---- 4. RichEditBox ---- */
#define XAML_RICH_MAX_TEXT  512U
#define XAML_RICH_MAX_SPANS 32U
#define XAML_RICH_MAX_UNDO  16U

#define XAML_FMT_BOLD       0x01U
#define XAML_FMT_ITALIC     0x02U
#define XAML_FMT_UNDERLINE  0x04U

typedef struct _XAML_TEXT_SPAN
{
    uint32_t Start;
    uint32_t Length;
    uint32_t Flags;
    uint32_t ColorArgb;
} XAML_TEXT_SPAN;

typedef struct _XAML_RICH_SNAPSHOT
{
    uint32_t TextLen;
    uint32_t SelStart;
    uint32_t SelEnd;
    char Text[XAML_RICH_MAX_TEXT];
    uint32_t SpanCount;
    XAML_TEXT_SPAN Spans[XAML_RICH_MAX_SPANS];
} XAML_RICH_SNAPSHOT;

typedef struct _XAML_RICH_EDIT
{
    XAML_RICH_SNAPSHOT Current;
    uint32_t UndoCount;
    uint32_t RedoCount;
    XAML_RICH_SNAPSHOT UndoStack[XAML_RICH_MAX_UNDO];
    XAML_RICH_SNAPSHOT RedoStack[XAML_RICH_MAX_UNDO];
} XAML_RICH_EDIT;

void XamlRichEditInit(XAML_RICH_EDIT *Edit);
int XamlRichEditSelect(XAML_RICH_EDIT *Edit, uint32_t Start, uint32_t End);
int XamlRichEditInsert(XAML_RICH_EDIT *Edit, const char *Text);
int XamlRichEditDeleteSelection(XAML_RICH_EDIT *Edit);
int XamlRichEditApplyFormat(XAML_RICH_EDIT *Edit, uint32_t Flags, uint32_t ColorArgb);
int XamlRichEditUndo(XAML_RICH_EDIT *Edit);
int XamlRichEditRedo(XAML_RICH_EDIT *Edit);

#endif /* __LIBERNT__ */
#endif /* LIBERNT_XAML_CONTROLS_H */
