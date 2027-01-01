/*
 * PROJECT:     LiberNT Windows.UI.Xaml (Unpackaged WinUI 3)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room XAML visual tree measure/arrange engine, AppWindow, and PRI integration
 */

#include <string.h>
#include "xaml_tree.h"
#include "../microsoft.internal.frameworkudk.system/pri_parser.h"

void XamlTreeInit(XAML_TREE *Tree)
{
    if (!Tree)
        return;
    memset(Tree, 0, sizeof(*Tree));
    Tree->RootIdx = XAML_NO_NODE;
}

int32_t XamlTreeAddNode(XAML_TREE *Tree, int32_t ParentIdx, uint32_t NodeId,
                        uint32_t Kind, int32_t ReqW, int32_t ReqH,
                        const XAML_THICKNESS *Margin)
{
    int32_t Idx;
    XAML_NODE *Node;

    if (!Tree || Tree->NodeCount >= XAML_MAX_NODES || ReqW < 0 || ReqH < 0)
        return XAML_NO_NODE;
    if (ParentIdx != XAML_NO_NODE &&
        (ParentIdx < 0 || (uint32_t)ParentIdx >= Tree->NodeCount || !Tree->Nodes[ParentIdx].InUse))
        return XAML_NO_NODE;

    Idx = (int32_t)Tree->NodeCount++;
    Node = &Tree->Nodes[Idx];
    memset(Node, 0, sizeof(*Node));
    Node->InUse = 1U;
    Node->Kind = Kind;
    Node->NodeId = NodeId;
    Node->ParentIdx = ParentIdx;
    Node->FirstChild = XAML_NO_NODE;
    Node->NextSibling = XAML_NO_NODE;
    Node->RequestedW = ReqW;
    Node->RequestedH = ReqH;
    Node->Visible = 1U;
    if (Margin)
        Node->Margin = *Margin;

    if (ParentIdx == XAML_NO_NODE)
    {
        if (Tree->RootIdx == XAML_NO_NODE)
            Tree->RootIdx = Idx;
    }
    else
    {
        int32_t Cur = Tree->Nodes[ParentIdx].FirstChild;
        if (Cur == XAML_NO_NODE)
        {
            Tree->Nodes[ParentIdx].FirstChild = Idx;
        }
        else
        {
            while (Tree->Nodes[Cur].NextSibling != XAML_NO_NODE)
                Cur = Tree->Nodes[Cur].NextSibling;
            Tree->Nodes[Cur].NextSibling = Idx;
        }
    }
    return Idx;
}

static int XamlMeasureInternal(XAML_TREE *Tree, int32_t Idx, int32_t AvailW, int32_t AvailH, uint32_t Depth)
{
    XAML_NODE *N;
    int32_t ContentW = 0, ContentH = 0;
    int32_t Child;
    int32_t MarginW, MarginH;

    if (!Tree || Idx < 0 || (uint32_t)Idx >= Tree->NodeCount || Depth > XAML_MAX_NODES)
        return 0;

    N = &Tree->Nodes[Idx];
    if (!N->Visible)
    {
        N->DesiredW = 0;
        N->DesiredH = 0;
        return 1;
    }

    MarginW = N->Margin.Left + N->Margin.Right;
    MarginH = N->Margin.Top + N->Margin.Bottom;
    if (AvailW < 0) AvailW = 0;
    if (AvailH < 0) AvailH = 0;

    Child = N->FirstChild;
    while (Child != XAML_NO_NODE)
    {
        int32_t CW, CH;
        if (!XamlMeasureInternal(Tree, Child,
                                 (AvailW > MarginW) ? (AvailW - MarginW) : 0,
                                 (AvailH > MarginH) ? (AvailH - MarginH) : 0,
                                 Depth + 1U))
            return 0;
        CW = Tree->Nodes[Child].DesiredW;
        CH = Tree->Nodes[Child].DesiredH;

        if (N->Kind == XAML_KIND_STACK_V)
        {
            if (CW > ContentW) ContentW = CW;
            ContentH += CH;
        }
        else if (N->Kind == XAML_KIND_STACK_H)
        {
            ContentW += CW;
            if (CH > ContentH) ContentH = CH;
        }
        else
        {
            if (CW > ContentW) ContentW = CW;
            if (CH > ContentH) ContentH = CH;
        }
        Child = Tree->Nodes[Child].NextSibling;
    }

    if (N->RequestedW > 0)
        ContentW = N->RequestedW;
    if (N->RequestedH > 0)
        ContentH = N->RequestedH;

    N->DesiredW = ContentW + MarginW;
    N->DesiredH = ContentH + MarginH;
    if (N->DesiredW > AvailW && AvailW > 0)
        N->DesiredW = AvailW;
    if (N->DesiredH > AvailH && AvailH > 0)
        N->DesiredH = AvailH;
    return 1;
}

int XamlTreeMeasure(XAML_TREE *Tree, int32_t NodeIdx, int32_t AvailW, int32_t AvailH)
{
    return XamlMeasureInternal(Tree, NodeIdx, AvailW, AvailH, 0U);
}

static int XamlArrangeInternal(XAML_TREE *Tree, int32_t Idx, const XAML_RECT *Rect, uint32_t Depth)
{
    XAML_NODE *N;
    int32_t InnerX, InnerY, InnerW, InnerH;
    int32_t CursorX, CursorY;
    int32_t Child;

    if (!Tree || !Rect || Idx < 0 || (uint32_t)Idx >= Tree->NodeCount || Depth > XAML_MAX_NODES)
        return 0;

    N = &Tree->Nodes[Idx];
    if (!N->Visible)
    {
        memset(&N->FinalRect, 0, sizeof(N->FinalRect));
        return 1;
    }

    InnerX = Rect->X + N->Margin.Left;
    InnerY = Rect->Y + N->Margin.Top;
    InnerW = Rect->Width - (N->Margin.Left + N->Margin.Right);
    InnerH = Rect->Height - (N->Margin.Top + N->Margin.Bottom);
    if (InnerW < 0) InnerW = 0;
    if (InnerH < 0) InnerH = 0;

    N->FinalRect.X = InnerX;
    N->FinalRect.Y = InnerY;
    N->FinalRect.Width = InnerW;
    N->FinalRect.Height = InnerH;

    CursorX = InnerX;
    CursorY = InnerY;
    Child = N->FirstChild;
    while (Child != XAML_NO_NODE)
    {
        XAML_RECT CRect;
        XAML_NODE *CN = &Tree->Nodes[Child];

        if (N->Kind == XAML_KIND_STACK_V)
        {
            CRect.X = InnerX;
            CRect.Y = CursorY;
            CRect.Width = InnerW;
            CRect.Height = CN->DesiredH;
            CursorY += CN->DesiredH;
        }
        else if (N->Kind == XAML_KIND_STACK_H)
        {
            CRect.X = CursorX;
            CRect.Y = InnerY;
            CRect.Width = CN->DesiredW;
            CRect.Height = InnerH;
            CursorX += CN->DesiredW;
        }
        else
        {
            CRect.X = InnerX;
            CRect.Y = InnerY;
            CRect.Width = (CN->DesiredW > 0 && CN->DesiredW < InnerW) ? CN->DesiredW : InnerW;
            CRect.Height = (CN->DesiredH > 0 && CN->DesiredH < InnerH) ? CN->DesiredH : InnerH;
        }

        if (!XamlArrangeInternal(Tree, Child, &CRect, Depth + 1U))
            return 0;
        Child = CN->NextSibling;
    }
    return 1;
}

int XamlTreeArrange(XAML_TREE *Tree, int32_t NodeIdx, const XAML_RECT *FinalRect)
{
    return XamlArrangeInternal(Tree, NodeIdx, FinalRect, 0U);
}

static int32_t XamlHitTestInternal(const XAML_TREE *Tree, int32_t Idx, int32_t X, int32_t Y, uint32_t Depth)
{
    const XAML_NODE *N;
    int32_t Child;
    int32_t DeepHit = XAML_NO_NODE;

    if (!Tree || Idx < 0 || (uint32_t)Idx >= Tree->NodeCount || Depth > XAML_MAX_NODES)
        return XAML_NO_NODE;

    N = &Tree->Nodes[Idx];
    if (!N->Visible)
        return XAML_NO_NODE;
    if (X < N->FinalRect.X || Y < N->FinalRect.Y ||
        X >= N->FinalRect.X + N->FinalRect.Width ||
        Y >= N->FinalRect.Y + N->FinalRect.Height)
        return XAML_NO_NODE;

    Child = N->FirstChild;
    while (Child != XAML_NO_NODE)
    {
        int32_t Hit = XamlHitTestInternal(Tree, Child, X, Y, Depth + 1U);
        if (Hit != XAML_NO_NODE)
            DeepHit = Hit;
        Child = Tree->Nodes[Child].NextSibling;
    }
    return (DeepHit != XAML_NO_NODE) ? DeepHit : Idx;
}

int32_t XamlTreeHitTest(const XAML_TREE *Tree, int32_t X, int32_t Y)
{
    if (!Tree || Tree->RootIdx == XAML_NO_NODE)
        return XAML_NO_NODE;
    return XamlHitTestInternal(Tree, Tree->RootIdx, X, Y, 0U);
}

void XamlAppWindowInit(XAML_APP_WINDOW *Win, int32_t X, int32_t Y, int32_t W, int32_t H, uint32_t Dpi)
{
    if (!Win)
        return;
    memset(Win, 0, sizeof(*Win));
    Win->Bounds.X = X;
    Win->Bounds.Y = Y;
    Win->Bounds.Width = (W > 0) ? W : 800;
    Win->Bounds.Height = (H > 0) ? H : 600;
    Win->Dpi = (Dpi >= 96U) ? Dpi : 96U;
    Win->PresenterKind = XAML_PRESENTER_OVERLAPPED;
    Win->IsVisible = 1U;
    XamlTreeInit(&Win->VisualTree);
}

int XamlAppWindowMoveAndResize(XAML_APP_WINDOW *Win, int32_t X, int32_t Y, int32_t W, int32_t H)
{
    if (!Win || W <= 0 || H <= 0)
        return 0;
    Win->Bounds.X = X;
    Win->Bounds.Y = Y;
    Win->Bounds.Width = W;
    Win->Bounds.Height = H;
    if (Win->VisualTree.RootIdx != XAML_NO_NODE)
    {
        XAML_RECT RootRect = { 0, 0, W, H };
        XamlTreeMeasure(&Win->VisualTree, Win->VisualTree.RootIdx, W, H);
        XamlTreeArrange(&Win->VisualTree, Win->VisualTree.RootIdx, &RootRect);
    }
    return 1;
}

int XamlAppWindowSetPresenter(XAML_APP_WINDOW *Win, uint32_t PresenterKind,
                              int32_t MonitorW, int32_t MonitorH)
{
    if (!Win || MonitorW <= 0 || MonitorH <= 0)
        return 0;
    if (PresenterKind > XAML_PRESENTER_FULLSCREEN)
        return 0;

    Win->PresenterKind = PresenterKind;
    if (PresenterKind == XAML_PRESENTER_FULLSCREEN)
        return XamlAppWindowMoveAndResize(Win, 0, 0, MonitorW, MonitorH);
    if (PresenterKind == XAML_PRESENTER_COMPACT_OVERLAY)
    {
        int32_t Cw = (Win->Bounds.Width < 500) ? Win->Bounds.Width : 500;
        int32_t Ch = (Win->Bounds.Height < 500) ? Win->Bounds.Height : 500;
        return XamlAppWindowMoveAndResize(Win, Win->Bounds.X, Win->Bounds.Y, Cw, Ch);
    }
    return 1;
}

int XamlAppWindowSetTitle(XAML_APP_WINDOW *Win, const char *Title)
{
    size_t Len;
    if (!Win || !Title)
        return 0;
    Len = strlen(Title);
    if (Len >= sizeof(Win->Title))
        Len = sizeof(Win->Title) - 1U;
    memcpy(Win->Title, Title, Len);
    Win->Title[Len] = '\0';
    return 1;
}

int XamlAppWindowResolvePriSection(const uint8_t *PriBytes, size_t PriSize,
                                   const char *SectionId, uint32_t *DataLenOut)
{
    PRI_FILE_INFO Info;
    PRI_SECTION_INFO Sec;

    if (!PriBytes || !SectionId)
        return 0;
    if (!PriValidateHeader(PriBytes, PriSize, &Info))
        return 0;
    if (!PriFindSection(PriBytes, PriSize, &Info, SectionId, &Sec))
        return 0;
    if (DataLenOut)
        *DataLenOut = Sec.DataLength;
    return 1;
}
