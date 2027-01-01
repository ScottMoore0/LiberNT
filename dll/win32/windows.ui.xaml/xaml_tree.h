/*
 * PROJECT:     LiberNT Windows.UI.Xaml (Unpackaged WinUI 3)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room XAML visual tree measure/arrange engine, AppWindow, and PRI integration
 */

#ifndef LIBERNT_XAML_TREE_H
#define LIBERNT_XAML_TREE_H

#include <stdint.h>
#include <stddef.h>

#define XAML_MAX_NODES          64U
#define XAML_NO_NODE            (-1)

#define XAML_KIND_PANEL         0U
#define XAML_KIND_STACK_V       1U
#define XAML_KIND_STACK_H       2U
#define XAML_KIND_LEAF          3U

#define XAML_PRESENTER_OVERLAPPED      0U
#define XAML_PRESENTER_COMPACT_OVERLAY 1U
#define XAML_PRESENTER_FULLSCREEN      2U

typedef struct _XAML_THICKNESS
{
    int32_t Left;
    int32_t Top;
    int32_t Right;
    int32_t Bottom;
} XAML_THICKNESS;

typedef struct _XAML_RECT
{
    int32_t X;
    int32_t Y;
    int32_t Width;
    int32_t Height;
} XAML_RECT;

typedef struct _XAML_NODE
{
    uint32_t InUse;
    uint32_t Kind;
    uint32_t NodeId;
    int32_t ParentIdx;
    int32_t FirstChild;
    int32_t NextSibling;
    int32_t RequestedW;
    int32_t RequestedH;
    XAML_THICKNESS Margin;
    int32_t DesiredW;
    int32_t DesiredH;
    XAML_RECT FinalRect;
    uint32_t Visible;
} XAML_NODE;

typedef struct _XAML_TREE
{
    uint32_t NodeCount;
    int32_t RootIdx;
    XAML_NODE Nodes[XAML_MAX_NODES];
} XAML_TREE;

typedef struct _XAML_APP_WINDOW
{
    XAML_RECT Bounds;
    uint32_t Dpi;
    uint32_t PresenterKind;
    uint32_t IsVisible;
    char Title[64];
    XAML_TREE VisualTree;
} XAML_APP_WINDOW;

void XamlTreeInit(XAML_TREE *Tree);
int32_t XamlTreeAddNode(XAML_TREE *Tree, int32_t ParentIdx, uint32_t NodeId,
                        uint32_t Kind, int32_t ReqW, int32_t ReqH,
                        const XAML_THICKNESS *Margin);
int XamlTreeMeasure(XAML_TREE *Tree, int32_t NodeIdx, int32_t AvailW, int32_t AvailH);
int XamlTreeArrange(XAML_TREE *Tree, int32_t NodeIdx, const XAML_RECT *FinalRect);
int32_t XamlTreeHitTest(const XAML_TREE *Tree, int32_t X, int32_t Y);

void XamlAppWindowInit(XAML_APP_WINDOW *Win, int32_t X, int32_t Y, int32_t W, int32_t H, uint32_t Dpi);
int XamlAppWindowMoveAndResize(XAML_APP_WINDOW *Win, int32_t X, int32_t Y, int32_t W, int32_t H);
int XamlAppWindowSetPresenter(XAML_APP_WINDOW *Win, uint32_t PresenterKind,
                              int32_t MonitorW, int32_t MonitorH);
int XamlAppWindowSetTitle(XAML_APP_WINDOW *Win, const char *Title);
int XamlAppWindowResolvePriSection(const uint8_t *PriBytes, size_t PriSize,
                                   const char *SectionId, uint32_t *DataLenOut);

#endif /* LIBERNT_XAML_TREE_H */
