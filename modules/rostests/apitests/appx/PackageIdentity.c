/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests Windows.ApplicationModel.Package identity behavior
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define COBJMACROS
#include <apitest.h>
#include <initguid.h>
#include <objbase.h>
#include <roapi.h>
#include <winstring.h>
#include <appmodel.h>

static const IID IID_IPackageStatics_Test = { 0x4e534bdf, 0x2960, 0x4878, { 0x97, 0xa4, 0x96, 0x24, 0xde, 0xb7, 0x2f, 0x2d } };

typedef struct IPackageStatics_Test IPackageStatics_Test;
typedef struct IPackageStatics_TestVtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageStatics_Test *, REFIID, void **);
    ULONG (WINAPI *AddRef)(IPackageStatics_Test *);
    ULONG (WINAPI *Release)(IPackageStatics_Test *);
    HRESULT (WINAPI *GetIids)(IPackageStatics_Test *, ULONG *, IID **);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageStatics_Test *, HSTRING *);
    HRESULT (WINAPI *GetTrustLevel)(IPackageStatics_Test *, TrustLevel *);
    HRESULT (WINAPI *get_Current)(IPackageStatics_Test *, IUnknown **);
} IPackageStatics_TestVtbl;
struct IPackageStatics_Test { const IPackageStatics_TestVtbl *lpVtbl; };

START_TEST(PackageIdentity)
{
    HSTRING ClassName = NULL;
    IActivationFactory *Factory = NULL;
    IPackageStatics_Test *Statics = NULL;
    IUnknown *Current = (IUnknown *)(ULONG_PTR)0x1;
    IInspectable *Inst = (IInspectable *)(ULONG_PTR)0x1;
    HRESULT Hr;

    Hr = RoInitialize(RO_INIT_SINGLETHREADED);
    ok(SUCCEEDED(Hr), "RoInitialize failed: 0x%08lx\n", Hr);
    if (FAILED(Hr))
        return;

    Hr = WindowsCreateString(L"Windows.ApplicationModel.Package", 32, &ClassName);
    ok_hex(Hr, S_OK);
    if (SUCCEEDED(Hr))
    {
        Hr = RoGetActivationFactory(ClassName, &IID_IActivationFactory, (void **)&Factory);
        ok_hex(Hr, S_OK);
        if (SUCCEEDED(Hr) && Factory)
        {
            Hr = IActivationFactory_ActivateInstance(Factory, &Inst);
            ok_hex(Hr, E_NOTIMPL);
            Hr = IActivationFactory_QueryInterface(Factory, &IID_IPackageStatics_Test, (void **)&Statics);
            ok_hex(Hr, S_OK);
            if (SUCCEEDED(Hr) && Statics)
            {
                Hr = Statics->lpVtbl->get_Current(Statics, &Current);
                ok_hex(Hr, HRESULT_FROM_WIN32(APPMODEL_ERROR_NO_PACKAGE));
                ok(Current == NULL, "Current package not cleared: %p\n", Current);
                Statics->lpVtbl->Release(Statics);
            }
            IActivationFactory_Release(Factory);
        }
        WindowsDeleteString(ClassName);
    }
    RoUninitialize();
}
