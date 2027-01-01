/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     WinUI 3 unpackaged XAML visual tree layout, AppWindow, and PRI integration tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../dll/win32/microsoft.internal.frameworkudk.system/pri_parser.c"
#include "../../dll/win32/windows.ui.xaml/xaml_tree.c"

static void Put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)(v >> 8); }
static void Put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU); p[3] = (uint8_t)(v >> 24);
}

int main(void)
{
    XAML_APP_WINDOW Win;
    XAML_THICKNESS M10 = { 10, 10, 10, 10 };
    int32_t Root, Header, Body;
    uint8_t Pri[128];
    uint32_t SecLen = 0;

    XamlAppWindowInit(&Win, 100, 100, 800, 600, 144U);
    HOST_CHECK(XamlAppWindowSetTitle(&Win, "Unpackaged WinUI 3") == 1);

    Root = XamlTreeAddNode(&Win.VisualTree, XAML_NO_NODE, 1, XAML_KIND_STACK_V, 0, 0, NULL);
    Header = XamlTreeAddNode(&Win.VisualTree, Root, 2, XAML_KIND_LEAF, 800, 60, NULL);
    Body = XamlTreeAddNode(&Win.VisualTree, Root, 3, XAML_KIND_LEAF, 400, 200, &M10);
    HOST_CHECK(Root == 0 && Header == 1 && Body == 2);

    HOST_CHECK(XamlAppWindowMoveAndResize(&Win, 50, 50, 1000, 700) == 1);
    HOST_CHECK(Win.VisualTree.Nodes[Header].FinalRect.Y == 0 && Win.VisualTree.Nodes[Header].FinalRect.Height == 60);
    HOST_CHECK(Win.VisualTree.Nodes[Body].FinalRect.Y == 70 && Win.VisualTree.Nodes[Body].FinalRect.Height == 200);
    HOST_CHECK(XamlTreeHitTest(&Win.VisualTree, 20, 30) == Header);
    HOST_CHECK(XamlTreeHitTest(&Win.VisualTree, 20, 100) == Body);

    /* Fullscreen presenter resizes window and re-layouts tree */
    HOST_CHECK(XamlAppWindowSetPresenter(&Win, XAML_PRESENTER_FULLSCREEN, 1920, 1080) == 1);
    HOST_CHECK(Win.Bounds.Width == 1920 && Win.Bounds.Height == 1080);
    HOST_CHECK(Win.VisualTree.Nodes[Header].FinalRect.Width == 1920);

    /* CompactOverlay clamps to 500x500 */
    HOST_CHECK(XamlAppWindowSetPresenter(&Win, XAML_PRESENTER_COMPACT_OVERLAY, 1920, 1080) == 1);
    HOST_CHECK(Win.Bounds.Width == 500 && Win.Bounds.Height == 500);

    /* PRI mrm_pri2 section lookup integration */
    memset(Pri, 0, sizeof(Pri));
    memcpy(Pri, "mrm_pri2", 8);
    Put32(Pri + 12, sizeof(Pri));
    Put32(Pri + 16, 32);
    Put32(Pri + 20, 64);
    Put16(Pri + 24, 1);
    memcpy(Pri + 32, "[mrm_res_map2_]", 15);
    Put32(Pri + 32 + 24, 0);
    Put32(Pri + 32 + 28, 48);
    HOST_CHECK(XamlAppWindowResolvePriSection(Pri, sizeof(Pri), "[mrm_res_map2_]", &SecLen) == 1);
    HOST_CHECK(SecLen == 48U);

    HOST_CHECK_DONE();
}
