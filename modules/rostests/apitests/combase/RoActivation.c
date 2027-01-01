/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests WinRT RoGetActivationFactory and RoActivateInstance guards
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define COBJMACROS
#include <apitest.h>
#include <initguid.h>
#include <objbase.h>
#include <roapi.h>
#include <winstring.h>

START_TEST(RoActivation)
{
    HMODULE Combase;
    HRESULT (WINAPI *pRoInitialize)(RO_INIT_TYPE);
    void (WINAPI *pRoUninitialize)(void);
    HRESULT (WINAPI *pRoGetActivationFactory)(HSTRING, REFIID, void **);
    HRESULT (WINAPI *pRoActivateInstance)(HSTRING, IInspectable **);
    IActivationFactory *Factory;
    IInspectable *Instance;
    HRESULT Hr;

    Combase = GetModuleHandleW(L"combase.dll");
    if (!Combase)
        Combase = LoadLibraryW(L"combase.dll");
    ok(Combase != NULL, "combase.dll not loaded\n");
    if (!Combase)
        return;

    pRoInitialize = (void *)GetProcAddress(Combase, "RoInitialize");
    pRoUninitialize = (void *)GetProcAddress(Combase, "RoUninitialize");
    pRoGetActivationFactory = (void *)GetProcAddress(Combase, "RoGetActivationFactory");
    pRoActivateInstance = (void *)GetProcAddress(Combase, "RoActivateInstance");
    if (!pRoInitialize || !pRoUninitialize || !pRoGetActivationFactory || !pRoActivateInstance)
    {
        skip("WinRT Ro* exports unavailable\n");
        return;
    }

    Hr = pRoInitialize(RO_INIT_SINGLETHREADED);
    ok(SUCCEEDED(Hr), "RoInitialize failed: 0x%08lx\n", Hr);
    if (FAILED(Hr))
        return;

    Factory = (IActivationFactory *)(ULONG_PTR)0x1;
    Hr = pRoGetActivationFactory(NULL, &IID_IActivationFactory, (void **)&Factory);
    ok_hex(Hr, E_INVALIDARG);
    ok(Factory == NULL, "Factory not cleared: %p\n", Factory);

    Instance = (IInspectable *)(ULONG_PTR)0x1;
    Hr = pRoActivateInstance(NULL, &Instance);
    ok_hex(Hr, E_INVALIDARG);
    ok(Instance == NULL, "Instance not cleared: %p\n", Instance);

    pRoUninitialize();
}
