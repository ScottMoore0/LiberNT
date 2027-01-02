/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify CoreTextServicesManager and ICoreTextEditContext Windows 11 24H2 parity
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <initguid.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <hostcheck.h>

static int FailNextAlloc = 0;
static void *TestCalloc(size_t n, size_t sz)
{
    if (FailNextAlloc)
    {
        FailNextAlloc = 0;
        return NULL;
    }
    return calloc(n, sz);
}
#define calloc TestCalloc

#include "dll/win32/windows.ui.core.textinput/services.c"
#undef calloc

typedef struct _TEST_HSTRING
{
    UINT32 Length;
    WCHAR Text[1];
} TEST_HSTRING;

static LONG LiveHStrings = 0;

int __cdecl ros_dbg_log(enum __wine_debug_class cls, struct __wine_debug_channel *ch, const char *name,
                        const char *fn, const int line, const char *fmt, ...)
{
    (void)cls; (void)ch; (void)name; (void)fn; (void)line; (void)fmt;
    return 1;
}
unsigned char __cdecl __wine_dbg_get_channel_flags(struct __wine_debug_channel *ch) { (void)ch; return 0; }
const char *__cdecl wine_dbg_sprintf(const char *fmt, ...) { (void)fmt; return ""; }

LPVOID WINAPI CoTaskMemAlloc(SIZE_T cb) { return malloc(cb); }
void WINAPI CoTaskMemFree(LPVOID pv) { free(pv); }

HRESULT WINAPI WindowsCreateString(LPCWSTR src, UINT32 len, HSTRING *out)
{
    TEST_HSTRING *hs;
    if (!out) return E_INVALIDARG;
    if (!len) { *out = NULL; return S_OK; }
    if (!src) return E_POINTER;
    hs = malloc(offsetof(TEST_HSTRING, Text) + (len + 1) * sizeof(WCHAR));
    if (!hs) return E_OUTOFMEMORY;
    hs->Length = len;
    memcpy(hs->Text, src, len * sizeof(WCHAR));
    hs->Text[len] = 0;
    LiveHStrings++;
    *out = (HSTRING)hs;
    return S_OK;
}

HRESULT WINAPI WindowsDuplicateString(HSTRING str, HSTRING *out)
{
    const TEST_HSTRING *hs = (const TEST_HSTRING *)str;
    if (!out) return E_INVALIDARG;
    if (!hs) { *out = NULL; return S_OK; }
    return WindowsCreateString(hs->Text, hs->Length, out);
}

HRESULT WINAPI WindowsDeleteString(HSTRING str)
{
    if (str)
    {
        LiveHStrings--;
        free((void *)str);
    }
    return S_OK;
}

PCWSTR WINAPI WindowsGetStringRawBuffer(HSTRING str, UINT32 *length)
{
    const TEST_HSTRING *hs = (const TEST_HSTRING *)str;
    if (!hs)
    {
        if (length) *length = 0;
        return L"";
    }
    if (length) *length = hs->Length;
    return hs->Text;
}

/* Mock event handler tracking refcount */
typedef struct _MOCK_HANDLER
{
    const IUnknownVtbl *lpVtbl;
    LONG ref;
} MOCK_HANDLER;

static LONG HandlerTotalRefs = 0;

static HRESULT WINAPI MockHandler_QI(IUnknown *i, REFIID iid, void **out)
{
    (void)iid;
    *out = i;
    IUnknown_AddRef(i);
    return S_OK;
}
static ULONG WINAPI MockHandler_AddRef(IUnknown *i)
{
    MOCK_HANDLER *m = (MOCK_HANDLER *)i;
    HandlerTotalRefs++;
    return (ULONG)(++m->ref);
}
static ULONG WINAPI MockHandler_Release(IUnknown *i)
{
    MOCK_HANDLER *m = (MOCK_HANDLER *)i;
    HandlerTotalRefs--;
    return (ULONG)(--m->ref);
}
static const IUnknownVtbl MockHandlerVtbl = { MockHandler_QI, MockHandler_AddRef, MockHandler_Release };

int main(void)
{
    ICoreTextServicesManagerStatics *Statics = NULL;
    ICoreTextServicesManager *Mgr = NULL;
    ICoreTextEditContext *Ctx = NULL;
    IInspectable *Inst = (IInspectable *)(ULONG_PTR)0xdeadbeef;
    HSTRING Hs = NULL, NameIn = NULL, NameOut = NULL;
    TrustLevel Tl = FullTrust;
    ULONG IidCount = 0;
    IID *Iids = NULL;
    CoreTextInputScope Scope = (CoreTextInputScope)-1;
    boolean ReadOnly = 2;
    CoreTextInputPaneDisplayPolicy Policy = (CoreTextInputPaneDisplayPolicy)-1;
    EventRegistrationToken Tok1 = {0}, Tok2 = {0};
    MOCK_HANDLER Handler = { &MockHandlerVtbl, 1 };
    CoreTextRange GoodRange = { 0, 5 }, BadRange = { 5, 2 }, NegRange = { -1, 0 };
    HRESULT Hr;

    /* 1. ActivateInstance must return E_NOTIMPL and clear *instance (Win11 24H2) */
    Hr = IActivationFactory_ActivateInstance(core_text_services_manager_factory, &Inst);
    HOST_CHECK_MSG(Hr == E_NOTIMPL && Inst == NULL, "ActivateInstance hr=%#x inst=%p", (unsigned)Hr, (void *)Inst);
    Hr = IActivationFactory_ActivateInstance(core_text_services_manager_factory, NULL);
    HOST_CHECK_MSG(Hr == E_POINTER, "ActivateInstance(NULL) hr=%#x", (unsigned)Hr);

    /* 2. GetForCurrentView + OOM + NULL guard */
    Hr = IActivationFactory_QueryInterface(core_text_services_manager_factory, &IID_ICoreTextServicesManagerStatics, (void **)&Statics);
    HOST_CHECK(Hr == S_OK && Statics != NULL);
    Hr = ICoreTextServicesManagerStatics_GetForCurrentView(Statics, NULL);
    HOST_CHECK(Hr == E_POINTER);
    FailNextAlloc = 1;
    Hr = ICoreTextServicesManagerStatics_GetForCurrentView(Statics, &Mgr);
    HOST_CHECK(Hr == E_OUTOFMEMORY && Mgr == NULL);

    Hr = ICoreTextServicesManagerStatics_GetForCurrentView(Statics, &Mgr);
    HOST_CHECK(Hr == S_OK && Mgr != NULL);

    /* 3. CreateEditContext + OOM + NULL guard */
    Hr = ICoreTextServicesManager_CreateEditContext(Mgr, NULL);
    HOST_CHECK(Hr == E_POINTER);
    FailNextAlloc = 1;
    Hr = ICoreTextServicesManager_CreateEditContext(Mgr, &Ctx);
    HOST_CHECK(Hr == E_OUTOFMEMORY && Ctx == NULL);

    Hr = ICoreTextServicesManager_CreateEditContext(Mgr, &Ctx);
    HOST_CHECK(Hr == S_OK && Ctx != NULL);
    if (!Ctx)
    {
        ICoreTextServicesManager_Release(Mgr);
        ICoreTextServicesManagerStatics_Release(Statics);
        return HOST_CHECK_DONE();
    }

    /* 4. IInspectable metadata matches Win11 24H2 */
    HOST_CHECK(ICoreTextEditContext_GetTrustLevel(Ctx, &Tl) == S_OK && Tl == BaseTrust);
    HOST_CHECK(ICoreTextEditContext_GetRuntimeClassName(Ctx, &Hs) == S_OK);
    HOST_CHECK(wcscmp(WindowsGetStringRawBuffer(Hs, NULL), L"Windows.UI.Text.Core.CoreTextEditContext") == 0);
    WindowsDeleteString(Hs);
    HOST_CHECK(ICoreTextEditContext_GetIids(Ctx, &IidCount, &Iids) == S_OK && IidCount == 1 && IsEqualGUID(&Iids[0], &IID_ICoreTextEditContext));
    CoTaskMemFree(Iids);

    /* 5. Default property values match Win11 24H2 */
    HOST_CHECK(ICoreTextEditContext_get_Name(Ctx, &NameOut) == S_OK && NameOut == NULL);
    HOST_CHECK(ICoreTextEditContext_get_InputScope(Ctx, &Scope) == S_OK && Scope == CoreTextInputScope_Default);
    HOST_CHECK(ICoreTextEditContext_get_IsReadOnly(Ctx, &ReadOnly) == S_OK && ReadOnly == 0);
    HOST_CHECK(ICoreTextEditContext_get_InputPaneDisplayPolicy(Ctx, &Policy) == S_OK && Policy == CoreTextInputPaneDisplayPolicy_Automatic);

    /* 6. Mutators & getters round-trip */
    WindowsCreateString(L"RichEdit1", 9, &NameIn);
    HOST_CHECK(ICoreTextEditContext_put_Name(Ctx, NameIn) == S_OK);
    WindowsDeleteString(NameIn);
    HOST_CHECK(ICoreTextEditContext_get_Name(Ctx, &NameOut) == S_OK);
    HOST_CHECK(wcscmp(WindowsGetStringRawBuffer(NameOut, NULL), L"RichEdit1") == 0);
    WindowsDeleteString(NameOut);

    HOST_CHECK(ICoreTextEditContext_put_InputScope(Ctx, CoreTextInputScope_Search) == S_OK);
    HOST_CHECK(ICoreTextEditContext_get_InputScope(Ctx, &Scope) == S_OK && Scope == CoreTextInputScope_Search);
    HOST_CHECK(ICoreTextEditContext_put_IsReadOnly(Ctx, 1) == S_OK);
    HOST_CHECK(ICoreTextEditContext_get_IsReadOnly(Ctx, &ReadOnly) == S_OK && ReadOnly == 1);
    HOST_CHECK(ICoreTextEditContext_put_InputPaneDisplayPolicy(Ctx, CoreTextInputPaneDisplayPolicy_Manual) == S_OK);
    HOST_CHECK(ICoreTextEditContext_get_InputPaneDisplayPolicy(Ctx, &Policy) == S_OK && Policy == CoreTextInputPaneDisplayPolicy_Manual);

    /* 7. Event handler registration, refcounting, removal, and teardown cleanup */
    HOST_CHECK(ICoreTextEditContext_add_TextUpdating(Ctx, NULL, &Tok1) == E_POINTER);
    HOST_CHECK(ICoreTextEditContext_add_TextUpdating(Ctx, (void *)&Handler, &Tok1) == S_OK && Tok1.value > 0);
    HOST_CHECK(ICoreTextEditContext_add_CompositionStarted(Ctx, (void *)&Handler, &Tok2) == S_OK && Tok2.value > Tok1.value);
    HOST_CHECK(HandlerTotalRefs == 2);
    HOST_CHECK(ICoreTextEditContext_remove_TextUpdating(Ctx, Tok1) == S_OK);
    HOST_CHECK(HandlerTotalRefs == 1);

    /* 8. Notify* methods & invalid range guards */
    HOST_CHECK(ICoreTextEditContext_NotifyFocusEnter(Ctx) == S_OK);
    HOST_CHECK(ICoreTextEditContext_NotifyTextChanged(Ctx, GoodRange, 5, GoodRange) == S_OK);
    HOST_CHECK(ICoreTextEditContext_NotifyTextChanged(Ctx, BadRange, 5, GoodRange) == E_INVALIDARG);
    HOST_CHECK(ICoreTextEditContext_NotifyTextChanged(Ctx, GoodRange, -1, GoodRange) == E_INVALIDARG);
    HOST_CHECK(ICoreTextEditContext_NotifySelectionChanged(Ctx, GoodRange) == S_OK);
    HOST_CHECK(ICoreTextEditContext_NotifySelectionChanged(Ctx, NegRange) == E_INVALIDARG);
    HOST_CHECK(ICoreTextEditContext_NotifyLayoutChanged(Ctx) == S_OK);
    HOST_CHECK(ICoreTextEditContext_NotifyFocusLeave(Ctx) == S_OK);

    /* Teardown releases remaining handler and stored HSTRING with 0 leaks */
    ICoreTextEditContext_Release(Ctx);
    HOST_CHECK_MSG(HandlerTotalRefs == 0, "handler ref leak: %d", (int)HandlerTotalRefs);
    HOST_CHECK_MSG(LiveHStrings == 0, "HSTRING leak: %d", (int)LiveHStrings);

    ICoreTextServicesManager_Release(Mgr);
    ICoreTextServicesManagerStatics_Release(Statics);
    return HOST_CHECK_DONE();
}
