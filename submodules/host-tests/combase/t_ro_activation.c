/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify RoGetActivationFactory/RoActivateInstance guards and RoRegisterActivationFactories lookup
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windef.h>
#include <hostcheck.h>

static WCHAR *host_wcsdup(const WCHAR *src)
{
    size_t len = 0;
    WCHAR *dst;
    if (!src) return NULL;
    while (src[len]) len++;
    dst = malloc((len + 1) * sizeof(*dst));
    if (dst) memcpy(dst, src, (len + 1) * sizeof(*dst));
    return dst;
}
#define wcsdup host_wcsdup
#ifndef DECLSPEC_HOTPATCH
#define DECLSPEC_HOTPATCH
#endif

#include "dll/win32/combase/roapi.c"

/* Lightweight host HSTRING implementation for testing roapi.c directly */
typedef struct _TEST_HSTRING
{
    UINT32 Length;
    WCHAR Text[1];
} TEST_HSTRING;

static int FakeAptInitialized = 1;
static struct apartment FakeApt;
static int RegServerValid = 1;
static int FailNextAlloc = 0;

static void *TestAlloc(size_t Size)
{
    if (FailNextAlloc)
    {
        FailNextAlloc = 0;
        return NULL;
    }
    return malloc(Size);
}

static HSTRING MakeHString(const WCHAR *Text)
{
    UINT32 Len = 0;
    TEST_HSTRING *Hs;
    if (!Text) return NULL;
    while (Text[Len]) Len++;
    Hs = malloc(offsetof(TEST_HSTRING, Text) + (Len + 1) * sizeof(WCHAR));
    Hs->Length = Len;
    memcpy(Hs->Text, Text, (Len + 1) * sizeof(WCHAR));
    return (HSTRING)Hs;
}

/* Stubs required by roapi.c */
int __cdecl ros_dbg_log(enum __wine_debug_class cls, struct __wine_debug_channel *ch, const char *name,
                        const char *fn, const int line, const char *fmt, ...)
{
    (void)cls; (void)ch; (void)name; (void)fn; (void)line; (void)fmt;
    return 1;
}
unsigned char __cdecl __wine_dbg_get_channel_flags(struct __wine_debug_channel *ch) { (void)ch; return 0; }
const char *__cdecl wine_dbg_sprintf(const char *fmt, ...) { (void)fmt; return ""; }
const char *__cdecl wine_dbgstr_wn(const WCHAR *text, int length) { (void)text; (void)length; return ""; }

WINBASEAPI VOID WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs) { (void)cs; }
WINBASEAPI VOID WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs) { (void)cs; }
WINBASEAPI VOID WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs) { (void)cs; }
WINBASEAPI VOID WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs) { (void)cs; }
WINBASEAPI DWORD WINAPI GetLastError(VOID) { return ERROR_MOD_NOT_FOUND; }
WINBASEAPI VOID WINAPI RaiseFailFastException(PEXCEPTION_RECORD er, PCONTEXT ctx, DWORD flags)
{
    (void)er; (void)ctx; (void)flags;
}
WINBASEAPI BOOL WINAPI FindActCtxSectionStringW(DWORD flags, const GUID *ext, ULONG id, LPCWSTR str,
                                                PACTCTX_SECTION_KEYED_DATA data)
{
    (void)flags; (void)ext; (void)id; (void)str; (void)data;
    return FALSE;
}
WINBASEAPI VOID WINAPI ReleaseActCtx(HANDLE h) { (void)h; }
WINBASEAPI HMODULE WINAPI LoadLibraryW(LPCWSTR name) { (void)name; return NULL; }
WINBASEAPI BOOL WINAPI FreeLibrary(HMODULE mod) { (void)mod; return TRUE; }
WINBASEAPI FARPROC WINAPI GetProcAddress(HMODULE mod, LPCSTR name) { (void)mod; (void)name; return NULL; }
WINBASEAPI DWORD WINAPI GetModuleFileNameW(HMODULE mod, LPWSTR buf, DWORD size)
{
    (void)mod; (void)buf; (void)size;
    return 0;
}
WINBASEAPI DWORD WINAPI GetFileAttributesW(LPCWSTR name) { (void)name; return INVALID_FILE_ATTRIBUTES; }
WINBASEAPI DWORD WINAPI ExpandEnvironmentStringsW(LPCWSTR src, LPWSTR dst, DWORD size)
{
    (void)src; (void)dst; (void)size;
    return 0;
}
WINADVAPI LSTATUS WINAPI RegOpenKeyExW(HKEY key, LPCWSTR subkey, DWORD opts, REGSAM sam, PHKEY out)
{
    (void)key; (void)opts; (void)sam;
    if (!RegServerValid)
        return ERROR_FILE_NOT_FOUND;
    /* Only simulate ActivatableClassId\<registered> keys for RoRegisterActivationFactories */
    if (subkey && wcsstr(subkey, L"ActivatableClassId\\"))
    {
        *out = (HKEY)0x1234;
        return ERROR_SUCCESS;
    }
    return ERROR_FILE_NOT_FOUND;
}
WINADVAPI LSTATUS WINAPI RegQueryValueExW(HKEY key, LPCWSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD size)
{
    (void)key; (void)res;
    if (name && !wcscmp(name, L"ActivationType"))
    {
        if (type) *type = REG_DWORD;
        if (data && size && *size >= sizeof(DWORD))
        {
            *(DWORD *)data = 1;
            *size = sizeof(DWORD);
            return ERROR_SUCCESS;
        }
    }
    return ERROR_FILE_NOT_FOUND;
}
WINADVAPI LSTATUS WINAPI RegCloseKey(HKEY key) { (void)key; return ERROR_SUCCESS; }

HRESULT WINAPI CoInitializeEx(LPVOID pvReserved, DWORD dwCoInit) { (void)pvReserved; (void)dwCoInit; return S_OK; }
void WINAPI CoUninitialize(void) {}
HRESULT WINAPI CoGetContextToken(ULONG_PTR *token) { *token = 1; return S_OK; }
HRESULT WINAPI CoGetObjectContext(REFIID riid, void **ppv) { (void)riid; *ppv = NULL; return E_NOTIMPL; }
HRESULT WINAPI CoMarshalInterface(IStream *s, REFIID riid, IUnknown *p, DWORD ctx, void *pv, DWORD flags)
{
    (void)s; (void)riid; (void)p; (void)ctx; (void)pv; (void)flags;
    return E_NOTIMPL;
}
HRESULT WINAPI CoUnmarshalInterface(IStream *s, REFIID riid, void **ppv)
{
    (void)s; (void)riid; *ppv = NULL;
    return E_NOTIMPL;
}
HRESULT WINAPI CoReleaseMarshalData(IStream *s) { (void)s; return S_OK; }
HRESULT WINAPI CreateStreamOnHGlobal(HGLOBAL h, BOOL del, IStream **pp) { (void)h; (void)del; *pp = NULL; return E_NOTIMPL; }

HRESULT ensure_mta(void) { return FakeAptInitialized ? S_OK : CO_E_NOTINITIALIZED; }
struct apartment *apartment_get_current_or_mta(void) { return FakeAptInitialized ? &FakeApt : NULL; }
void apartment_release(struct apartment *apt) { (void)apt; }
HRESULT apartment_track_dll(struct apartment *apt, const WCHAR *path) { (void)apt; (void)path; return S_OK; }
HRESULT WINAPI RoGetAgileReference(enum AgileReferenceOptions opt, REFIID riid, IUnknown *obj, IAgileReference **ref);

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
BOOL WINAPI WindowsIsStringEmpty(HSTRING str)
{
    const TEST_HSTRING *hs = (const TEST_HSTRING *)str;
    return !hs || hs->Length == 0;
}
HRESULT WINAPI WindowsDuplicateString(HSTRING str, HSTRING *out)
{
    const TEST_HSTRING *hs = (const TEST_HSTRING *)str;
    TEST_HSTRING *copy;
    if (!out) return E_INVALIDARG;
    if (!hs) { *out = NULL; return S_OK; }
    copy = TestAlloc(offsetof(TEST_HSTRING, Text) + (hs->Length + 1) * sizeof(WCHAR));
    if (!copy) { *out = NULL; return E_OUTOFMEMORY; }
    copy->Length = hs->Length;
    memcpy(copy->Text, hs->Text, (hs->Length + 1) * sizeof(WCHAR));
    *out = (HSTRING)copy;
    return S_OK;
}
HRESULT WINAPI WindowsDeleteString(HSTRING str)
{
    free((void *)str);
    return S_OK;
}

/* Mock IActivationFactory & IInspectable */
static LONG FactoryRefs = 0;
static LONG InstanceRefs = 0;
static int CallbackCalls = 0;
static int ReturnNullFactory = 0;
static HRESULT FactoryQiResult = S_OK;

typedef struct _MOCK_INSPECTABLE
{
    IInspectable iface;
    LONG ref;
} MOCK_INSPECTABLE;

static HRESULT WINAPI MockInst_QI(IInspectable *iface, REFIID riid, void **out)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IInspectable))
    {
        *out = iface;
        IInspectable_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI MockInst_AddRef(IInspectable *iface)
{
    MOCK_INSPECTABLE *m = (MOCK_INSPECTABLE *)iface;
    InstanceRefs++;
    return (ULONG)(++m->ref);
}
static ULONG WINAPI MockInst_Release(IInspectable *iface)
{
    MOCK_INSPECTABLE *m = (MOCK_INSPECTABLE *)iface;
    LONG r = --m->ref;
    InstanceRefs--;
    if (r == 0) free(m);
    return (ULONG)r;
}
static HRESULT WINAPI MockInst_GetIids(IInspectable *i, ULONG *c, IID **ids) { (void)i; *c = 0; *ids = NULL; return S_OK; }
static HRESULT WINAPI MockInst_GetName(IInspectable *i, HSTRING *n) { (void)i; *n = NULL; return S_OK; }
static HRESULT WINAPI MockInst_GetTrust(IInspectable *i, TrustLevel *t) { (void)i; *t = BaseTrust; return S_OK; }

static const IInspectableVtbl MockInstVtbl = {
    MockInst_QI, MockInst_AddRef, MockInst_Release,
    MockInst_GetIids, MockInst_GetName, MockInst_GetTrust
};

typedef struct _MOCK_FACTORY
{
    IActivationFactory iface;
    LONG ref;
} MOCK_FACTORY;

static HRESULT WINAPI MockFac_QI(IActivationFactory *iface, REFIID riid, void **out)
{
    if (FAILED(FactoryQiResult))
    {
        *out = NULL;
        return FactoryQiResult;
    }
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IInspectable) ||
        IsEqualGUID(riid, &IID_IActivationFactory))
    {
        *out = iface;
        IActivationFactory_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI MockFac_AddRef(IActivationFactory *iface)
{
    MOCK_FACTORY *m = (MOCK_FACTORY *)iface;
    FactoryRefs++;
    return (ULONG)(++m->ref);
}
static ULONG WINAPI MockFac_Release(IActivationFactory *iface)
{
    MOCK_FACTORY *m = (MOCK_FACTORY *)iface;
    LONG r = --m->ref;
    FactoryRefs--;
    if (r == 0) free(m);
    return (ULONG)r;
}
static HRESULT WINAPI MockFac_GetIids(IActivationFactory *i, ULONG *c, IID **ids) { (void)i; *c = 0; *ids = NULL; return S_OK; }
static HRESULT WINAPI MockFac_GetName(IActivationFactory *i, HSTRING *n) { (void)i; *n = NULL; return S_OK; }
static HRESULT WINAPI MockFac_GetTrust(IActivationFactory *i, TrustLevel *t) { (void)i; *t = BaseTrust; return S_OK; }
static HRESULT WINAPI MockFac_Activate(IActivationFactory *i, IInspectable **out)
{
    MOCK_INSPECTABLE *inst;
    (void)i;
    if (!out) return E_POINTER;
    inst = calloc(1, sizeof(*inst));
    inst->iface.lpVtbl = &MockInstVtbl;
    inst->ref = 1;
    InstanceRefs++;
    *out = &inst->iface;
    return S_OK;
}

static const IActivationFactoryVtbl MockFacVtbl = {
    MockFac_QI, MockFac_AddRef, MockFac_Release,
    MockFac_GetIids, MockFac_GetName, MockFac_GetTrust,
    MockFac_Activate
};

static HRESULT WINAPI MockFactoryCallback(HSTRING classid, IActivationFactory **factory)
{
    MOCK_FACTORY *fac;
    (void)classid;
    CallbackCalls++;
    if (ReturnNullFactory)
    {
        *factory = NULL;
        return S_OK;
    }
    fac = calloc(1, sizeof(*fac));
    fac->iface.lpVtbl = &MockFacVtbl;
    fac->ref = 1;
    FactoryRefs++;
    *factory = &fac->iface;
    return S_OK;
}

int main(void)
{
    HSTRING EmptyHs = MakeHString(L"");
    HSTRING Cls1 = MakeHString(L"Contoso.WinUI.SampleControl");
    HSTRING Cls2 = MakeHString(L"Contoso.WinUI.SecondControl");
    HSTRING Classes[2] = { Cls1, Cls2 };
    PFNGETACTIVATIONFACTORY Callbacks[2] = { MockFactoryCallback, MockFactoryCallback };
    RO_REGISTRATION_COOKIE Cookie = NULL;
    IActivationFactory *Af = (IActivationFactory *)(ULONG_PTR)0x1;
    IInspectable *Inst = (IInspectable *)(ULONG_PTR)0x1;
    HRESULT Hr;

    /* 1. NULL / empty guards matching Windows 11 24H2 */
    Hr = RoGetActivationFactory(NULL, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(Hr == E_INVALIDARG && Af == NULL, "NULL classid hr=%#x af=%p", (unsigned)Hr, (void *)Af);

    Af = (IActivationFactory *)(ULONG_PTR)0x1;
    Hr = RoGetActivationFactory(EmptyHs, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(Hr == E_INVALIDARG && Af == NULL, "empty classid hr=%#x af=%p", (unsigned)Hr, (void *)Af);

    Hr = RoActivateInstance(NULL, &Inst);
    HOST_CHECK_MSG(Hr == E_INVALIDARG && Inst == NULL, "RoActivateInstance(NULL) hr=%#x inst=%p", (unsigned)Hr, (void *)Inst);

    Inst = (IInspectable *)(ULONG_PTR)0x1;
    Hr = RoActivateInstance(EmptyHs, &Inst);
    HOST_CHECK_MSG(Hr == E_INVALIDARG && Inst == NULL, "RoActivateInstance(empty) hr=%#x inst=%p", (unsigned)Hr, (void *)Inst);

    Hr = RoActivateInstance(Cls1, NULL);
    HOST_CHECK_MSG(Hr == E_INVALIDARG, "RoActivateInstance(NULL out) hr=%#x", (unsigned)Hr);

    /* 2. OOM setup failure cleanup guard in RoRegisterActivationFactories */
    FailNextAlloc = 1;
    Hr = RoRegisterActivationFactories(Classes, Callbacks, 2, &Cookie);
    HOST_CHECK_MSG(Hr == E_OUTOFMEMORY && Cookie == NULL, "OOM registration hr=%#x cookie=%p", (unsigned)Hr, (void *)Cookie);

    /* 3. Register two classes and resolve both via RoGetActivationFactory + RoActivateInstance */
    Hr = RoRegisterActivationFactories(Classes, Callbacks, 2, &Cookie);
    HOST_CHECK_MSG(Hr == S_OK && Cookie != NULL, "register hr=%#x cookie=%p", (unsigned)Hr, (void *)Cookie);

    CallbackCalls = 0;
    Hr = RoGetActivationFactory(Cls1, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(Hr == S_OK && Af != NULL && CallbackCalls == 1, "resolve Cls1 hr=%#x calls=%d", (unsigned)Hr, CallbackCalls);
    if (Af) IActivationFactory_Release(Af);
    HOST_CHECK_MSG(FactoryRefs == 0, "factory ref leak: %d", (int)FactoryRefs);

    Inst = NULL;
    Hr = RoActivateInstance(Cls2, &Inst);
    HOST_CHECK_MSG(Hr == S_OK && Inst != NULL && CallbackCalls == 2, "activate Cls2 hr=%#x calls=%d", (unsigned)Hr, CallbackCalls);
    if (Inst) IInspectable_Release(Inst);
    HOST_CHECK_MSG(FactoryRefs == 0 && InstanceRefs == 0, "ref leak fac=%d inst=%d", (int)FactoryRefs, (int)InstanceRefs);

    /* 4. QI failure must still release the factory cleanly */
    FactoryQiResult = E_NOINTERFACE;
    Af = (IActivationFactory *)(ULONG_PTR)0x1;
    Hr = RoGetActivationFactory(Cls1, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(Hr == E_NOINTERFACE && Af == NULL && FactoryRefs == 0, "QI fail cleanup hr=%#x refs=%d", (unsigned)Hr, (int)FactoryRefs);
    FactoryQiResult = S_OK;

    /* 5. Callback returning S_OK with NULL factory must not crash */
    ReturnNullFactory = 1;
    Af = (IActivationFactory *)(ULONG_PTR)0x1;
    Hr = RoGetActivationFactory(Cls1, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(Hr == E_UNEXPECTED && Af == NULL, "null factory guard hr=%#x", (unsigned)Hr);
    ReturnNullFactory = 0;

    /* 6. Revocation removes both classes from lookup */
    RoRevokeActivationFactories(Cookie);
    RegServerValid = 0;
    Af = (IActivationFactory *)(ULONG_PTR)0x1;
    Hr = RoGetActivationFactory(Cls1, &IID_IActivationFactory, (void **)&Af);
    HOST_CHECK_MSG(FAILED(Hr) && Af == NULL, "revoked Cls1 should fail, hr=%#x", (unsigned)Hr);

    WindowsDeleteString(EmptyHs);
    WindowsDeleteString(Cls1);
    WindowsDeleteString(Cls2);
    return HOST_CHECK_DONE();
}
