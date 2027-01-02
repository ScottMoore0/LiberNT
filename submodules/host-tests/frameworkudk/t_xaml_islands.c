/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify XAML Islands HWND hosting, focus traversal, Composition expressions, and Mica/Acrylic backdrop
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <math.h>
#include <hostcheck.h>
#include "dll/win32/microsoft.internal.frameworkudk.system/pri_parser.c"
#include "dll/win32/windows.ui.xaml/xaml_tree.c"
#include "dll/win32/windows.ui.xaml/xaml_islands.c"

static int NearF(float a, float b)
{
    float d = a - b;
    return (d < 0.0f ? -d : d) < 0.001f;
}

int main(void)
{
    XAML_ISLAND_HOST Host;
    XAML_EXPR_ANIM Anim;
    XAML_SPRING_STATE Spring;
    XAML_BACKDROP_RESOLVED Back;
    int32_t Root, Btn1, Btn2, Focused = -1;
    uint32_t Departed = 0;
    float Out = 0.0f;
    float Zero = 0.0f;
    float NanVal = Zero / Zero;

    /* 1. XAML Islands attach/detach, resize propagation, focus traversal & depart */
    XamlIslandInit(&Host);
    Root = XamlTreeAddNode(&Host.VisualTree, XAML_NO_NODE, 1, XAML_KIND_STACK_V, 0, 0, NULL);
    Btn1 = XamlTreeAddNode(&Host.VisualTree, Root, 2, XAML_KIND_LEAF, 200, 40, NULL);
    Btn2 = XamlTreeAddNode(&Host.VisualTree, Root, 3, XAML_KIND_LEAF, 200, 40, NULL);
    HOST_CHECK(XamlIslandRegisterFocusable(&Host, Btn1) == 1);
    HOST_CHECK(XamlIslandRegisterFocusable(&Host, Btn2) == 1);
    HOST_CHECK(XamlIslandRegisterFocusable(&Host, 99) == 0);

    HOST_CHECK(XamlIslandAttach(&Host, 0ULL, 800, 600) == 0);
    HOST_CHECK(XamlIslandAttach(&Host, 0x10042ULL, 800, 0) == 0);
    HOST_CHECK(XamlIslandAttach(&Host, 0x10042ULL, 800, 600) == 1);
    HOST_CHECK(XamlIslandAttach(&Host, 0x10042ULL, 800, 600) == 0); /* reject double-attach */
    HOST_CHECK(Host.VisualTree.Nodes[Btn2].FinalRect.Y == 40);

    HOST_CHECK(XamlIslandResize(&Host, 1024, 768) == 1 && Host.Width == 1024 && Host.Height == 768);
    HOST_CHECK(XamlIslandResize(&Host, -1, 768) == 0);

    /* Focus traversal: First -> Next -> Next (departs back to Win32 host!) */
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_FIRST, &Focused, &Departed) == 1 && Focused == Btn1 && Departed == 0U);
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_NEXT, &Focused, &Departed) == 1 && Focused == Btn2 && Departed == 0U);
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_NEXT, &Focused, &Departed) == 1 && Focused == XAML_NO_NODE && Departed == 1U);
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_LAST, &Focused, &Departed) == 1 && Focused == Btn2 && Departed == 0U);
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_PREVIOUS, &Focused, &Departed) == 1 && Focused == Btn1 && Departed == 0U);
    HOST_CHECK(XamlIslandNavigateFocus(&Host, XAML_FOCUS_PREVIOUS, &Focused, &Departed) == 1 && Focused == XAML_NO_NODE && Departed == 1U);

    /* Pointer down updates focus to hit focusable node */
    HOST_CHECK(XamlIslandHandlePointerDown(&Host, 50, 55) == Btn2 && Host.FocusedSlot == 1);
    HOST_CHECK(XamlIslandDetach(&Host) == 1 && Host.Attached == 0U && Host.FocusedSlot == -1);
    HOST_CHECK(XamlIslandDetach(&Host) == 0); /* reject double-detach */

    /* 2. Composition expression animations & damped spring */
    Anim.Kind = XAML_EXPR_PARALLAX;
    Anim.ParamA = -0.5f;
    Anim.ParamB = 0.0f;
    Anim.MinVal = -120.0f;
    Anim.MaxVal = 0.0f;
    HOST_CHECK(XamlExprEval(&Anim, 100.0f, &Out) == 1 && NearF(Out, -50.0f));
    HOST_CHECK(XamlExprEval(&Anim, 500.0f, &Out) == 1 && NearF(Out, -120.0f));
    HOST_CHECK(XamlExprEval(&Anim, NanVal, &Out) == 0);

    Anim.Kind = XAML_EXPR_LERP;
    Anim.ParamA = 10.0f;
    Anim.ParamB = 30.0f;
    HOST_CHECK(XamlExprEval(&Anim, 0.25f, &Out) == 1 && NearF(Out, 15.0f));
    HOST_CHECK(XamlExprEval(&Anim, 2.0f, &Out) == 1 && NearF(Out, 30.0f)); /* clamped to 1.0 */

    Spring.Value = 0.0f;
    Spring.Velocity = 0.0f;
    Spring.Target = 100.0f;
    Spring.Stiffness = 200.0f;
    Spring.Damping = 20.0f;
    HOST_CHECK(XamlExprSpringStep(&Spring, 0.0f) == 0);
    HOST_CHECK(XamlExprSpringStep(&Spring, 0.5f) == 0); /* > 0.25s rejected */
    for (int step = 0; step < 60; step++)
        HOST_CHECK(XamlExprSpringStep(&Spring, 0.016f) == 1);
    HOST_CHECK(Spring.Value > 90.0f && Spring.Value < 110.0f);

    /* 3. Mica / MicaAlt / Acrylic backdrop visual properties */
    HOST_CHECK(XamlBackdropCompute(XAML_BACKDROP_MICA, 1, 0, 1, 0.0f, 0.0f, &Back) == 1);
    HOST_CHECK(Back.UseFallbackSolid == 0U && Back.SamplesWallpaper == 1U && NearF(Back.EffectiveTintOpacity, 0.8f));

    /* Inactive window falls back to solid surface */
    HOST_CHECK(XamlBackdropCompute(XAML_BACKDROP_MICA, 0, 0, 1, 0.5f, 0.5f, &Back) == 1);
    HOST_CHECK(Back.UseFallbackSolid == 1U && Back.SamplesWallpaper == 0U && NearF(Back.EffectiveTintOpacity, 1.0f));

    /* High contrast overrides Acrylic to solid with 0 blur */
    HOST_CHECK(XamlBackdropCompute(XAML_BACKDROP_ACRYLIC, 1, 1, 0, 0.6f, 0.8f, &Back) == 1);
    HOST_CHECK(Back.UseFallbackSolid == 1U && NearF(Back.BlurRadius, 0.0f));

    /* Active Acrylic clamps opacity to [0, 1] and sets 30px blur */
    HOST_CHECK(XamlBackdropCompute(XAML_BACKDROP_ACRYLIC, 1, 0, 0, 1.5f, -0.2f, &Back) == 1);
    HOST_CHECK(Back.UseFallbackSolid == 0U && NearF(Back.EffectiveTintOpacity, 1.0f) &&
               NearF(Back.EffectiveLuminosityOpacity, 0.0f) && NearF(Back.BlurRadius, 30.0f));

    /* NaN opacity rejected */
    HOST_CHECK(XamlBackdropCompute(XAML_BACKDROP_ACRYLIC, 1, 0, 0, NanVal, 0.5f, &Back) == 0);

    return HOST_CHECK_DONE();
}
