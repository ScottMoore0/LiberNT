/*
 * PROJECT:     LiberNT Windows.UI.Xaml (XAML Islands & Composition Backdrop/Expressions)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room DesktopWindowXamlSource Win32 HWND host, Composition expression evaluator, and Mica/Acrylic backdrop resolver
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "xaml_islands.h"

#ifdef __LIBERNT__

static int XamlIsFiniteF(float V)
{
    /* Portable NaN and Inf check without requiring -lm */
    if (V != V)
        return 0;
    if (V - V != 0.0f)
        return 0;
    return 1;
}

static float XamlClampF(float V, float Lo, float Hi)
{
    if (V < Lo)
        return Lo;
    if (V > Hi)
        return Hi;
    return V;
}

/* ==================== 1. XAML Islands Host ==================== */

void XamlIslandInit(XAML_ISLAND_HOST *Host)
{
    if (!Host)
        return;
    memset(Host, 0, sizeof(*Host));
    Host->FocusedSlot = -1;
    XamlTreeInit(&Host->VisualTree);
}

int XamlIslandAttach(XAML_ISLAND_HOST *Host, uint64_t HostHwnd, int32_t Width, int32_t Height)
{
    if (!Host || HostHwnd == 0ULL || Width <= 0 || Height <= 0)
        return 0;
    if (Host->Attached)
        return 0;
    Host->HostHwnd = HostHwnd;
    Host->Attached = 1U;
    Host->Width = Width;
    Host->Height = Height;
    if (Host->VisualTree.RootIdx != XAML_NO_NODE)
    {
        XAML_RECT Rect = { 0, 0, Width, Height };
        XamlTreeMeasure(&Host->VisualTree, Host->VisualTree.RootIdx, Width, Height);
        XamlTreeArrange(&Host->VisualTree, Host->VisualTree.RootIdx, &Rect);
    }
    return 1;
}

int XamlIslandDetach(XAML_ISLAND_HOST *Host)
{
    if (!Host || !Host->Attached)
        return 0;
    Host->HostHwnd = 0ULL;
    Host->Attached = 0U;
    Host->FocusedSlot = -1;
    return 1;
}

int XamlIslandResize(XAML_ISLAND_HOST *Host, int32_t Width, int32_t Height)
{
    if (!Host || !Host->Attached || Width <= 0 || Height <= 0)
        return 0;
    Host->Width = Width;
    Host->Height = Height;
    if (Host->VisualTree.RootIdx != XAML_NO_NODE)
    {
        XAML_RECT Rect = { 0, 0, Width, Height };
        XamlTreeMeasure(&Host->VisualTree, Host->VisualTree.RootIdx, Width, Height);
        XamlTreeArrange(&Host->VisualTree, Host->VisualTree.RootIdx, &Rect);
    }
    return 1;
}

int XamlIslandRegisterFocusable(XAML_ISLAND_HOST *Host, int32_t NodeIdx)
{
    if (!Host || NodeIdx < 0 || (uint32_t)NodeIdx >= Host->VisualTree.NodeCount)
        return 0;
    if (Host->FocusableCount >= XAML_ISLAND_MAX_FOCUSABLES)
        return 0;
    Host->FocusableNodes[Host->FocusableCount++] = NodeIdx;
    return 1;
}

int XamlIslandNavigateFocus(XAML_ISLAND_HOST *Host, uint32_t Reason, int32_t *FocusedNodeOut, uint32_t *DepartedOut)
{
    if (FocusedNodeOut)
        *FocusedNodeOut = XAML_NO_NODE;
    if (DepartedOut)
        *DepartedOut = 0U;
    if (!Host || !Host->Attached || Reason > XAML_FOCUS_PREVIOUS)
        return 0;
    if (Host->FocusableCount == 0U)
    {
        Host->FocusedSlot = -1;
        if (DepartedOut)
            *DepartedOut = 1U;
        return 1;
    }

    if (Reason == XAML_FOCUS_FIRST)
    {
        Host->FocusedSlot = 0;
    }
    else if (Reason == XAML_FOCUS_LAST)
    {
        Host->FocusedSlot = (int32_t)Host->FocusableCount - 1;
    }
    else if (Reason == XAML_FOCUS_NEXT)
    {
        if (Host->FocusedSlot < 0)
        {
            Host->FocusedSlot = 0;
        }
        else if ((uint32_t)(Host->FocusedSlot + 1) >= Host->FocusableCount)
        {
            Host->FocusedSlot = -1;
            if (DepartedOut)
                *DepartedOut = 1U;
            return 1;
        }
        else
        {
            Host->FocusedSlot++;
        }
    }
    else /* XAML_FOCUS_PREVIOUS */
    {
        if (Host->FocusedSlot <= 0)
        {
            Host->FocusedSlot = -1;
            if (DepartedOut)
                *DepartedOut = 1U;
            return 1;
        }
        Host->FocusedSlot--;
    }

    if (FocusedNodeOut)
        *FocusedNodeOut = Host->FocusableNodes[Host->FocusedSlot];
    return 1;
}

int32_t XamlIslandHandlePointerDown(XAML_ISLAND_HOST *Host, int32_t X, int32_t Y)
{
    int32_t Hit;
    uint32_t I;

    if (!Host || !Host->Attached)
        return XAML_NO_NODE;
    Hit = XamlTreeHitTest(&Host->VisualTree, X, Y);
    if (Hit != XAML_NO_NODE)
    {
        for (I = 0; I < Host->FocusableCount; I++)
        {
            if (Host->FocusableNodes[I] == Hit)
            {
                Host->FocusedSlot = (int32_t)I;
                break;
            }
        }
    }
    return Hit;
}

/* ==================== 2. Composition Expression Animations ==================== */

int XamlExprEval(const XAML_EXPR_ANIM *Anim, float Input, float *OutValue)
{
    float Result;

    if (!Anim || !OutValue || !XamlIsFiniteF(Input))
        return 0;
    if (!XamlIsFiniteF(Anim->ParamA) || !XamlIsFiniteF(Anim->ParamB) ||
        !XamlIsFiniteF(Anim->MinVal) || !XamlIsFiniteF(Anim->MaxVal))
        return 0;

    switch (Anim->Kind)
    {
        case XAML_EXPR_LINEAR:
            Result = Anim->ParamA * Input + Anim->ParamB;
            break;
        case XAML_EXPR_CLAMP:
            if (Anim->MinVal > Anim->MaxVal)
                return 0;
            Result = XamlClampF(Input, Anim->MinVal, Anim->MaxVal);
            break;
        case XAML_EXPR_LERP:
        {
            float T = XamlClampF(Input, 0.0f, 1.0f);
            Result = Anim->ParamA + (Anim->ParamB - Anim->ParamA) * T;
            break;
        }
        case XAML_EXPR_PARALLAX:
            if (Anim->MinVal > Anim->MaxVal)
                return 0;
            Result = XamlClampF(Input * Anim->ParamA + Anim->ParamB, Anim->MinVal, Anim->MaxVal);
            break;
        default:
            return 0;
    }

    if (!XamlIsFiniteF(Result))
        return 0;
    *OutValue = Result;
    return 1;
}

int XamlExprSpringStep(XAML_SPRING_STATE *Spring, float DtSeconds)
{
    float Accel;

    if (!Spring || !XamlIsFiniteF(DtSeconds) || DtSeconds <= 0.0f || DtSeconds > 0.25f)
        return 0;
    if (!XamlIsFiniteF(Spring->Value) || !XamlIsFiniteF(Spring->Velocity) ||
        !XamlIsFiniteF(Spring->Target) || !XamlIsFiniteF(Spring->Stiffness) ||
        !XamlIsFiniteF(Spring->Damping) || Spring->Stiffness <= 0.0f || Spring->Damping < 0.0f)
        return 0;

    Accel = -Spring->Stiffness * (Spring->Value - Spring->Target) - Spring->Damping * Spring->Velocity;
    Spring->Velocity += Accel * DtSeconds;
    Spring->Value += Spring->Velocity * DtSeconds;
    return XamlIsFiniteF(Spring->Value) && XamlIsFiniteF(Spring->Velocity);
}

/* ==================== 3. Mica / MicaAlt / Acrylic Backdrop ==================== */

int XamlBackdropCompute(uint32_t Kind, uint32_t IsWindowActive, uint32_t IsHighContrast,
                        uint32_t IsDarkTheme, float TintOpacity, float LuminosityOpacity,
                        XAML_BACKDROP_RESOLVED *Out)
{
    float ClampedTint, ClampedLum;

    if (!Out || Kind > XAML_BACKDROP_ACRYLIC)
        return 0;
    if (!XamlIsFiniteF(TintOpacity) || !XamlIsFiniteF(LuminosityOpacity))
        return 0;

    memset(Out, 0, sizeof(*Out));
    Out->Kind = Kind;
    ClampedTint = XamlClampF(TintOpacity, 0.0f, 1.0f);
    ClampedLum = XamlClampF(LuminosityOpacity, 0.0f, 1.0f);

    if (Kind == XAML_BACKDROP_NONE || IsHighContrast || !IsWindowActive)
    {
        Out->UseFallbackSolid = 1U;
        Out->SamplesWallpaper = 0U;
        Out->TintColorArgb = IsDarkTheme ? 0xFF202020U : 0xFFF3F3F3U;
        Out->EffectiveTintOpacity = 1.0f;
        Out->EffectiveLuminosityOpacity = 1.0f;
        Out->BlurRadius = 0.0f;
        return 1;
    }

    if (Kind == XAML_BACKDROP_MICA || Kind == XAML_BACKDROP_MICA_ALT)
    {
        Out->UseFallbackSolid = 0U;
        Out->SamplesWallpaper = 1U;
        Out->TintColorArgb = IsDarkTheme ?
            ((Kind == XAML_BACKDROP_MICA_ALT) ? 0xFF0A0A0AU : 0xFF202020U) :
            ((Kind == XAML_BACKDROP_MICA_ALT) ? 0xFFDADADAU : 0xFFF3F3F3U);
        Out->EffectiveTintOpacity = (ClampedTint > 0.0f) ? ClampedTint : (IsDarkTheme ? 0.8f : 0.5f);
        Out->EffectiveLuminosityOpacity = (ClampedLum > 0.0f) ? ClampedLum : 1.0f;
        Out->BlurRadius = 0.0f;
        return 1;
    }

    /* XAML_BACKDROP_ACRYLIC */
    Out->UseFallbackSolid = 0U;
    Out->SamplesWallpaper = 0U;
    Out->TintColorArgb = IsDarkTheme ? 0xFF2C2C2CU : 0xFFFCFCFCU;
    Out->EffectiveTintOpacity = ClampedTint;
    Out->EffectiveLuminosityOpacity = ClampedLum;
    Out->BlurRadius = 30.0f;
    return 1;
}

#endif /* __LIBERNT__ */
