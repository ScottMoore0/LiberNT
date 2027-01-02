/*
 * PROJECT:     LiberNT Windows.UI.Xaml (XAML Islands & Composition Backdrop/Expressions)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room DesktopWindowXamlSource Win32 HWND host, Composition expression evaluator, and Mica/Acrylic backdrop resolver
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_XAML_ISLANDS_H
#define LIBERNT_XAML_ISLANDS_H

#include <stdint.h>
#include <stddef.h>
#include "xaml_tree.h"

#ifdef __LIBERNT__

/* ---- 1. XAML Islands (DesktopWindowXamlSource Win32 Interop Host) ---- */
#define XAML_ISLAND_MAX_FOCUSABLES 32U

#define XAML_FOCUS_FIRST    0U
#define XAML_FOCUS_LAST     1U
#define XAML_FOCUS_NEXT     2U
#define XAML_FOCUS_PREVIOUS 3U

typedef struct _XAML_ISLAND_HOST
{
    uint64_t HostHwnd;
    uint32_t Attached;
    int32_t Width;
    int32_t Height;
    int32_t FocusedSlot;
    uint32_t FocusableCount;
    int32_t FocusableNodes[XAML_ISLAND_MAX_FOCUSABLES];
    XAML_TREE VisualTree;
} XAML_ISLAND_HOST;

void XamlIslandInit(XAML_ISLAND_HOST *Host);
int XamlIslandAttach(XAML_ISLAND_HOST *Host, uint64_t HostHwnd, int32_t Width, int32_t Height);
int XamlIslandDetach(XAML_ISLAND_HOST *Host);
int XamlIslandResize(XAML_ISLAND_HOST *Host, int32_t Width, int32_t Height);
int XamlIslandRegisterFocusable(XAML_ISLAND_HOST *Host, int32_t NodeIdx);
int XamlIslandNavigateFocus(XAML_ISLAND_HOST *Host, uint32_t Reason, int32_t *FocusedNodeOut, uint32_t *DepartedOut);
int32_t XamlIslandHandlePointerDown(XAML_ISLAND_HOST *Host, int32_t X, int32_t Y);

/* ---- 2. Windows.UI.Composition Expression Animation Evaluator ---- */
#define XAML_EXPR_LINEAR   0U
#define XAML_EXPR_CLAMP    1U
#define XAML_EXPR_LERP     2U
#define XAML_EXPR_PARALLAX 3U

typedef struct _XAML_EXPR_ANIM
{
    uint32_t Kind;
    float ParamA;
    float ParamB;
    float MinVal;
    float MaxVal;
} XAML_EXPR_ANIM;

typedef struct _XAML_SPRING_STATE
{
    float Value;
    float Velocity;
    float Target;
    float Stiffness;
    float Damping;
} XAML_SPRING_STATE;

int XamlExprEval(const XAML_EXPR_ANIM *Anim, float Input, float *OutValue);
int XamlExprSpringStep(XAML_SPRING_STATE *Spring, float DtSeconds);

/* ---- 3. Composition Acrylic / Mica / MicaAlt Backdrop Visual Properties ---- */
#define XAML_BACKDROP_NONE     0U
#define XAML_BACKDROP_MICA     1U
#define XAML_BACKDROP_MICA_ALT 2U
#define XAML_BACKDROP_ACRYLIC  3U

typedef struct _XAML_BACKDROP_RESOLVED
{
    uint32_t Kind;
    uint32_t UseFallbackSolid;
    uint32_t SamplesWallpaper;
    uint32_t TintColorArgb;
    float EffectiveTintOpacity;
    float EffectiveLuminosityOpacity;
    float BlurRadius;
} XAML_BACKDROP_RESOLVED;

int XamlBackdropCompute(uint32_t Kind, uint32_t IsWindowActive, uint32_t IsHighContrast,
                        uint32_t IsDarkTheme, float TintOpacity, float LuminosityOpacity,
                        XAML_BACKDROP_RESOLVED *Out);

#endif /* __LIBERNT__ */
#endif /* LIBERNT_XAML_ISLANDS_H */
