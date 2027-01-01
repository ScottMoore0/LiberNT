/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify WinUI 3 ItemsRepeater virtualization, TabView, NavigationView, and RichEditBox engines
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <string.h>
#include <hostcheck.h>
#include "dll/win32/windows.ui.xaml/xaml_controls.c"

int main(void)
{
    XAML_VIRTUAL_LIST List;
    XAML_TAB_VIEW Tabs;
    XAML_NAV_VIEW Nav;
    XAML_RICH_EDIT Edit;

    /* 1. ItemsRepeater / ListView virtualization with 100,000 items */
    HOST_CHECK(XamlVirtualListInit(NULL, 10, 40, 200) == 0);
    HOST_CHECK(XamlVirtualListInit(&List, 100000U, 0, 200) == 0);
    HOST_CHECK(XamlVirtualListInit(&List, 100000U, 40, 200) == 1);
    HOST_CHECK(List.FirstVisible == 0U && List.LastVisible == 4U && List.RealizedCount == 5U);
    HOST_CHECK(XamlVirtualListHitTest(&List, 0) == 0);
    HOST_CHECK(XamlVirtualListHitTest(&List, 199) == 4);
    HOST_CHECK(XamlVirtualListHitTest(&List, 200) == -1);
    HOST_CHECK(XamlVirtualListHitTest(&List, -1) == -1);

    /* Scroll mid-list: previous slots recycle, only visible window realized */
    HOST_CHECK(XamlVirtualListScrollTo(&List, 40000) == 1);
    HOST_CHECK(List.FirstVisible == 1000U && List.LastVisible == 1004U && List.RealizedCount == 5U);
    HOST_CHECK(List.RecycleCount == 5U);
    HOST_CHECK(XamlVirtualListHitTest(&List, 80) == 1002);

    /* Clamp scroll past end and negative */
    HOST_CHECK(XamlVirtualListScrollTo(&List, 99999999) == 1);
    HOST_CHECK(List.ScrollOffset == 100000 * 40 - 200);
    HOST_CHECK(List.LastVisible == 99999U);
    HOST_CHECK(XamlVirtualListScrollTo(&List, -50) == 1 && List.ScrollOffset == 0);

    /* 2. TabView lifecycle, non-closable guard, selection fallback, reorder */
    XamlTabViewInit(&Tabs);
    HOST_CHECK(Tabs.SelectedIndex == -1);
    HOST_CHECK(XamlTabViewAddTab(&Tabs, 10, "Pinned", 0) == 0);
    HOST_CHECK(XamlTabViewAddTab(&Tabs, 20, "PowerShell", 1) == 1);
    HOST_CHECK(XamlTabViewAddTab(&Tabs, 30, "Ubuntu", 1) == 2);
    HOST_CHECK(Tabs.SelectedIndex == 0);
    HOST_CHECK(XamlTabViewClose(&Tabs, 0) == 0); /* non-closable protected */
    HOST_CHECK(XamlTabViewSelect(&Tabs, 2) == 1 && Tabs.SelectedIndex == 2);
    HOST_CHECK(XamlTabViewReorder(&Tabs, 2, 1) == 1);
    HOST_CHECK(Tabs.Tabs[1].TabId == 30 && Tabs.SelectedIndex == 1);
    HOST_CHECK(XamlTabViewClose(&Tabs, 1) == 1);
    HOST_CHECK(Tabs.Count == 2U && Tabs.Tabs[1].TabId == 20 && Tabs.SelectedIndex == 1);
    HOST_CHECK(XamlTabViewClose(&Tabs, 1) == 1);
    HOST_CHECK(Tabs.Count == 1U && Tabs.SelectedIndex == 0);

    /* 3. NavigationView adaptive breakpoints (640/641/1007/1008) & back-stack */
    XamlNavViewInit(&Nav, XAML_NAV_MODE_AUTO);
    HOST_CHECK(XamlNavViewUpdateWidth(&Nav, 0) == 0);
    HOST_CHECK(XamlNavViewUpdateWidth(&Nav, 640) == 1 && Nav.EffectiveMode == XAML_NAV_MODE_MINIMAL && Nav.PaneWidth == 0);
    HOST_CHECK(XamlNavViewUpdateWidth(&Nav, 641) == 1 && Nav.EffectiveMode == XAML_NAV_MODE_COMPACT && Nav.PaneWidth == 48);
    HOST_CHECK(XamlNavViewUpdateWidth(&Nav, 1007) == 1 && Nav.EffectiveMode == XAML_NAV_MODE_COMPACT);
    HOST_CHECK(XamlNavViewUpdateWidth(&Nav, 1008) == 1 && Nav.EffectiveMode == XAML_NAV_MODE_EXPANDED && Nav.PaneWidth == 320);
    HOST_CHECK(XamlNavViewSetPaneOpen(&Nav, 0) == 1 && Nav.IsPaneOpen == 0U);
    HOST_CHECK(XamlNavViewNavigate(&Nav, 101) == 1);
    HOST_CHECK(XamlNavViewNavigate(&Nav, 202) == 1);
    HOST_CHECK(XamlNavViewNavigate(&Nav, 303) == 1);
    HOST_CHECK(Nav.BackCount == 2U && Nav.SelectedItemId == 303U);
    HOST_CHECK(XamlNavViewGoBack(&Nav) == 1 && Nav.SelectedItemId == 202U);
    HOST_CHECK(XamlNavViewGoBack(&Nav) == 1 && Nav.SelectedItemId == 101U);
    HOST_CHECK(XamlNavViewGoBack(&Nav) == 0);

    /* 4. RichEditBox insert, format spans, range delete/shift, undo/redo, overflow guard */
    XamlRichEditInit(&Edit);
    HOST_CHECK(XamlRichEditInsert(&Edit, "Hello World") == 1);
    HOST_CHECK(strcmp(Edit.Current.Text, "Hello World") == 0);
    HOST_CHECK(XamlRichEditSelect(&Edit, 11, 6) == 1 && Edit.Current.SelStart == 6U && Edit.Current.SelEnd == 11U);
    HOST_CHECK(XamlRichEditApplyFormat(&Edit, XAML_FMT_BOLD | XAML_FMT_UNDERLINE, 0xFF0078D4U) == 1);
    HOST_CHECK(Edit.Current.SpanCount == 1U && Edit.Current.Spans[0].Start == 6U && Edit.Current.Spans[0].Length == 5U);

    /* Insert prefix -> span shifts right by 3 */
    HOST_CHECK(XamlRichEditSelect(&Edit, 0, 0) == 1);
    HOST_CHECK(XamlRichEditInsert(&Edit, "Hi ") == 1);
    HOST_CHECK(strcmp(Edit.Current.Text, "Hi Hello World") == 0);
    HOST_CHECK(Edit.Current.Spans[0].Start == 9U && Edit.Current.Spans[0].Length == 5U);

    /* Undo & Redo round-trip */
    HOST_CHECK(XamlRichEditUndo(&Edit) == 1 && strcmp(Edit.Current.Text, "Hello World") == 0 && Edit.Current.Spans[0].Start == 6U);
    HOST_CHECK(XamlRichEditRedo(&Edit) == 1 && strcmp(Edit.Current.Text, "Hi Hello World") == 0 && Edit.Current.Spans[0].Start == 9U);

    /* Delete inside formatted span shrinks it */
    HOST_CHECK(XamlRichEditSelect(&Edit, 10, 12) == 1);
    HOST_CHECK(XamlRichEditDeleteSelection(&Edit) == 1);
    HOST_CHECK(strcmp(Edit.Current.Text, "Hi Hello Wld") == 0);
    HOST_CHECK(Edit.Current.SpanCount == 1U && Edit.Current.Spans[0].Length == 3U);

    return HOST_CHECK_DONE();
}
