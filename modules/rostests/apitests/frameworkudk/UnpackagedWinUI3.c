/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     End-to-end unpackaged WinUI 3 runtime surface test (WinRT, CoreMessaging, DComp, DirectManipulation)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <initguid.h>
#include <dcomp.h>
#include <dispatcherqueue.h>

typedef HRESULT (WINAPI *PFN_TRY_CREATE_PKG_DEP)(
    PSID, PCWSTR, ULONGLONG, DWORD, DWORD, PCWSTR, DWORD, PWSTR *);
typedef HRESULT (WINAPI *PFN_ADD_PKG_DEP)(
    PCWSTR, INT32, DWORD, PVOID *, PWSTR *);
typedef HRESULT (WINAPI *PFN_REMOVE_PKG_DEP)(PVOID);
typedef HRESULT (WINAPI *PFN_DELETE_PKG_DEP)(PCWSTR);

static void TestDynamicDependencyApis(void)
{
    HMODULE Kb = GetModuleHandleW(L"kernelbase.dll");
    PFN_TRY_CREATE_PKG_DEP pTryCreate;
    PFN_ADD_PKG_DEP pAdd;
    PFN_REMOVE_PKG_DEP pRemove;
    PFN_DELETE_PKG_DEP pDelete;
    PWSTR DepId = NULL, FullName = NULL;
    PVOID Ctx = NULL;
    HRESULT Hr;

    ok(Kb != NULL, "kernelbase.dll loaded\n");
    if (!Kb) return;

    pTryCreate = (PFN_TRY_CREATE_PKG_DEP)GetProcAddress(Kb, "TryCreatePackageDependency");
    pAdd = (PFN_ADD_PKG_DEP)GetProcAddress(Kb, "AddPackageDependency");
    pRemove = (PFN_REMOVE_PKG_DEP)GetProcAddress(Kb, "RemovePackageDependency");
    pDelete = (PFN_DELETE_PKG_DEP)GetProcAddress(Kb, "DeletePackageDependency");
    ok(pTryCreate != NULL && pAdd != NULL && pRemove != NULL && pDelete != NULL,
       "Dynamic Dependency APIs exported by kernelbase\n");
    if (!pTryCreate || !pAdd || !pRemove || !pDelete) return;

    Hr = pTryCreate(NULL, L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe",
                    ((ULONGLONG)1 << 48) | ((ULONGLONG)6 << 32), 0x04, 0, NULL, 0, &DepId);
    if (SUCCEEDED(Hr))
    {
        ok(DepId != NULL && DepId[0] != L'\0', "TryCreatePackageDependency returned id\n");
        Hr = pAdd(DepId, 0, 0, &Ctx, &FullName);
        if (SUCCEEDED(Hr))
        {
            ok(Ctx != NULL, "AddPackageDependency returned context\n");
            ok(SUCCEEDED(pRemove(Ctx)), "RemovePackageDependency succeeded\n");
            if (FullName) HeapFree(GetProcessHeap(), 0, FullName);
        }
        ok(SUCCEEDED(pDelete(DepId)), "DeletePackageDependency succeeded\n");
        HeapFree(GetProcessHeap(), 0, DepId);
    }
}

static void TestCoreMessagingAndDComp(void)
{
    HMODULE Cm = LoadLibraryW(L"coremessaging.dll");
    HMODULE Dc = LoadLibraryW(L"dcomp.dll");
    HRESULT Hr;

    ok(Cm != NULL, "coremessaging.dll loaded\n");
    ok(Dc != NULL, "dcomp.dll loaded\n");

    Hr = RoInitialize(RO_INIT_SINGLETHREADED);
    ok(SUCCEEDED(Hr), "RoInitialize failed: 0x%08lx\n", Hr);

    if (Cm)
    {
        typedef HRESULT (WINAPI *PFN_CREATE_DQC)(DispatcherQueueOptions, PVOID *);
        PFN_CREATE_DQC pCreate = (PFN_CREATE_DQC)GetProcAddress(Cm, "CreateDispatcherQueueController");
        ok(pCreate != NULL, "CreateDispatcherQueueController exported\n");
        if (pCreate)
        {
            DispatcherQueueOptions Opts = { sizeof(Opts), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
            IUnknown *Ctrl = NULL;
            Hr = pCreate(Opts, (PVOID *)&Ctrl);
            ok(SUCCEEDED(Hr) && Ctrl != NULL, "CreateDispatcherQueueController hr=0x%08lx\n", Hr);
            if (Ctrl) IUnknown_Release(Ctrl);
        }
        FreeLibrary(Cm);
    }

    if (Dc)
    {
        typedef HRESULT (WINAPI *PFN_DCOMP_CREATE)(IDXGIDevice *, REFIID, void **);
        PFN_DCOMP_CREATE pCreate = (PFN_DCOMP_CREATE)GetProcAddress(Dc, "DCompositionCreateDevice");
        ok(pCreate != NULL, "DCompositionCreateDevice exported\n");
        if (pCreate)
        {
            IDCompositionDevice *Dev = NULL;
            Hr = pCreate(NULL, &IID_IDCompositionDevice, (void **)&Dev);
            ok(SUCCEEDED(Hr) && Dev != NULL, "DCompositionCreateDevice hr=0x%08lx\n", Hr);
            if (Dev)
            {
                IDCompositionVisual *Vis = NULL;
                Hr = IDCompositionDevice_CreateVisual(Dev, &Vis);
                ok(SUCCEEDED(Hr) && Vis != NULL, "CreateVisual hr=0x%08lx\n", Hr);
                if (Vis)
                {
                    ok(SUCCEEDED(IDCompositionVisual_SetOffsetX(Vis, 12.0f)), "SetOffsetX\n");
                    ok(SUCCEEDED(IDCompositionVisual_SetOffsetY(Vis, 24.0f)), "SetOffsetY\n");
                    IDCompositionVisual_Release(Vis);
                }
                ok(SUCCEEDED(IDCompositionDevice_Commit(Dev)), "Commit\n");
                IDCompositionDevice_Release(Dev);
            }
        }
        FreeLibrary(Dc);
    }

    if (SUCCEEDED(Hr))
        RoUninitialize();
}

#include "xaml_tree.h"

static void TestXamlVisualTreeAndPri(void)
{
    XAML_APP_WINDOW Win;
    int32_t Root, Header, Body;
    uint8_t Pri[128];
    uint32_t SecLen = 0;

    XamlAppWindowInit(&Win, 0, 0, 800, 600, 96U);
    Root = XamlTreeAddNode(&Win.VisualTree, XAML_NO_NODE, 1, XAML_KIND_STACK_V, 0, 0, NULL);
    Header = XamlTreeAddNode(&Win.VisualTree, Root, 2, XAML_KIND_LEAF, 800, 48, NULL);
    Body = XamlTreeAddNode(&Win.VisualTree, Root, 3, XAML_KIND_LEAF, 800, 400, NULL);
    ok(Root == 0 && Header == 1 && Body == 2, "XAML visual tree nodes created\n");
    ok(XamlAppWindowMoveAndResize(&Win, 0, 0, 1280, 720) == 1, "AppWindow MoveAndResize\n");
    ok(Win.VisualTree.Nodes[Body].FinalRect.Y == 48, "StackPanel arranged Body below Header\n");
    ok(XamlTreeHitTest(&Win.VisualTree, 100, 100) == Body, "XAML hit-test resolved Body\n");

    ZeroMemory(Pri, sizeof(Pri));
    memcpy(Pri, "mrm_pri2", 8);
    Pri[12] = 128;
    Pri[16] = 32;
    Pri[20] = 64;
    Pri[24] = 1;
    memcpy(Pri + 32, "[mrm_res_map2_]", 15);
    Pri[32 + 28] = 40;
    ok(XamlAppWindowResolvePriSection(Pri, sizeof(Pri), "[mrm_res_map2_]", &SecLen) == 1 && SecLen == 40U,
       "Unpackaged mrm_pri2 section lookup succeeded\n");
}

START_TEST(UnpackagedWinUI3)
{
    TestDynamicDependencyApis();
    TestCoreMessagingAndDComp();
    TestXamlVisualTreeAndPri();
}
