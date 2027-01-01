/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify Windows.ApplicationModel.Package IPackageId and InstalledLocation path/name
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <initguid.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <hostcheck.h>

static int FailAllocAfter = -1;
static int LiveBlocks = 0;

static void *TestCalloc(size_t n, size_t sz)
{
    void *p;
    if (FailAllocAfter == 0)
        return NULL;
    if (FailAllocAfter > 0)
        FailAllocAfter--;
    p = calloc(n, sz);
    if (p) LiveBlocks++;
    return p;
}
static void TestFree(void *p)
{
    if (p) LiveBlocks--;
    free(p);
}

#define calloc TestCalloc
#define free TestFree
#include "dll/win32/windows.applicationmodel/package.c"
#undef calloc
#undef free

typedef struct _TEST_HSTRING
{
    UINT32 Length;
    WCHAR Text[1];
} TEST_HSTRING;

static LONG LiveHStrings = 0;
static int IsPackaged = 1;
static const WCHAR *MockPkgPath = L"C:\\Program Files\\WindowsApps\\Contoso.DemoApp_1.2.3.4_x64__8wekyb3d8bbwe\\";
static const WCHAR *MockFullName = L"Contoso.DemoApp_1.2.3.4_x64__8wekyb3d8bbwe";
static const WCHAR *MockFamilyName = L"Contoso.DemoApp_8wekyb3d8bbwe";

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
WINBASEAPI DWORD WINAPI GetLastError(VOID) { return ERROR_FILE_NOT_FOUND; }
WINBASEAPI DWORD WINAPI GetModuleFileNameW(HMODULE m, LPWSTR buf, DWORD sz)
{
    static const WCHAR fallback[] = L"C:\\Apps\\Fallback\\app.exe";
    (void)m;
    if (sz <= ARRAY_SIZE(fallback)) return 0;
    wcscpy(buf, fallback);
    return (DWORD)(ARRAY_SIZE(fallback) - 1);
}
HRESULT WINAPI PathCchRemoveFileSpec(PWSTR path, size_t cch)
{
    WCHAR *slash = wcsrchr(path, L'\\');
    (void)cch;
    if (slash) *slash = 0;
    return S_OK;
}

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

static LONG CopyOutStr(const WCHAR *src, UINT32 *len, PWSTR dst)
{
    UINT32 need = (UINT32)wcslen(src) + 1;
    if (!IsPackaged) return APPMODEL_ERROR_NO_PACKAGE;
    if (!dst || *len < need)
    {
        *len = need;
        return ERROR_INSUFFICIENT_BUFFER;
    }
    memcpy(dst, src, need * sizeof(WCHAR));
    *len = need;
    return ERROR_SUCCESS;
}

LONG WINAPI GetCurrentPackageFullName(UINT32 *len, PWSTR dst) { return CopyOutStr(MockFullName, len, dst); }
LONG WINAPI GetCurrentPackageFamilyName(UINT32 *len, PWSTR dst) { return CopyOutStr(MockFamilyName, len, dst); }
LONG WINAPI GetCurrentPackagePath(UINT32 *len, PWSTR dst) { return CopyOutStr(MockPkgPath, len, dst); }

LONG WINAPI GetCurrentPackageId(UINT32 *bufLen, BYTE *buf)
{
    static const WCHAR Name[] = L"Contoso.DemoApp";
    static const WCHAR Pub[] = L"CN=Contoso";
    static const WCHAR PubId[] = L"8wekyb3d8bbwe";
    static const WCHAR ResId[] = L"scale-200";
    UINT32 need = (UINT32)(sizeof(PACKAGE_ID) + sizeof(Name) + sizeof(Pub) + sizeof(PubId) + sizeof(ResId));
    PACKAGE_ID *pid;
    WCHAR *cur;

    if (!IsPackaged) return APPMODEL_ERROR_NO_PACKAGE;
    if (!buf || *bufLen < need)
    {
        *bufLen = need;
        return ERROR_INSUFFICIENT_BUFFER;
    }
    pid = (PACKAGE_ID *)buf;
    memset(pid, 0, sizeof(*pid));
    pid->processorArchitecture = ProcessorArchitecture_X64;
    pid->version.Major = 1;
    pid->version.Minor = 2;
    pid->version.Build = 3;
    pid->version.Revision = 4;
    cur = (WCHAR *)(pid + 1);
    pid->name = cur; memcpy(cur, Name, sizeof(Name)); cur += ARRAY_SIZE(Name);
    pid->publisher = cur; memcpy(cur, Pub, sizeof(Pub)); cur += ARRAY_SIZE(Pub);
    pid->publisherId = cur; memcpy(cur, PubId, sizeof(PubId)); cur += ARRAY_SIZE(PubId);
    pid->resourceId = cur; memcpy(cur, ResId, sizeof(ResId));
    *bufLen = need;
    return ERROR_SUCCESS;
}

static void CheckHStr(HSTRING *hs, const WCHAR *expected, const char *label)
{
    HOST_CHECK_MSG(*hs != NULL && wcscmp(WindowsGetStringRawBuffer(*hs, NULL), expected) == 0,
                   "%s mismatch", label);
    WindowsDeleteString(*hs);
    *hs = NULL;
}

int main(void)
{
    IPackageStatics *Statics = NULL;
    IPackage *Pkg = NULL;
    IPackageId *Pid = NULL;
    IStorageFolder *Folder = NULL;
    IStorageItem *Item = NULL;
    PackageVersion Ver;
    __x_ABI_CWindows_CSystem_CProcessorArchitecture Arch = ProcessorArchitecture_Unknown;
    HSTRING Hs = NULL;
    boolean Flag = 2;
    TrustLevel Tl = FullTrust;
    HRESULT Hr;

    HOST_CHECK(IActivationFactory_QueryInterface(package_factory, &IID_IPackageStatics, (void **)&Statics) == S_OK);

    /* 1. Unpackaged process returns APPMODEL_ERROR_NO_PACKAGE */
    IsPackaged = 0;
    Pkg = (IPackage *)(ULONG_PTR)0x1;
    Hr = IPackageStatics_get_Current(Statics, &Pkg);
    HOST_CHECK(Hr == HRESULT_FROM_WIN32(APPMODEL_ERROR_NO_PACKAGE) && Pkg == NULL);

    /* 2. Packaged process resolves IPackage, IPackageId, and InstalledLocation */
    IsPackaged = 1;
    Hr = IPackageStatics_get_Current(Statics, &Pkg);
    HOST_CHECK(Hr == S_OK && Pkg != NULL);

    /* OOM cleanup guard in get_Id */
    FailAllocAfter = 0;
    Hr = IPackage_get_Id(Pkg, &Pid);
    HOST_CHECK(Hr == E_OUTOFMEMORY && Pid == NULL);
    FailAllocAfter = 1;
    Hr = IPackage_get_Id(Pkg, &Pid);
    HOST_CHECK(Hr == E_OUTOFMEMORY && Pid == NULL);
    FailAllocAfter = -1;

    /* NULL guard */
    HOST_CHECK(IPackage_get_Id(Pkg, NULL) == E_INVALIDARG);
    HOST_CHECK(IPackage_get_IsFramework(Pkg, NULL) == E_INVALIDARG);
    HOST_CHECK(IPackage_get_IsFramework(Pkg, &Flag) == S_OK && Flag == 0);

    Hr = IPackage_get_Id(Pkg, &Pid);
    HOST_CHECK(Hr == S_OK && Pid != NULL);
    if (Pid)
    {
        HOST_CHECK(IPackageId_GetTrustLevel(Pid, &Tl) == S_OK && Tl == BaseTrust);
        HOST_CHECK(IPackageId_GetRuntimeClassName(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, L"Windows.ApplicationModel.PackageId", "RuntimeClassName");

        HOST_CHECK(IPackageId_get_Name(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, L"Contoso.DemoApp", "Name");
        HOST_CHECK(IPackageId_get_Publisher(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, L"CN=Contoso", "Publisher");
        HOST_CHECK(IPackageId_get_PublisherId(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, L"8wekyb3d8bbwe", "PublisherId");
        HOST_CHECK(IPackageId_get_ResourceId(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, L"scale-200", "ResourceId");
        HOST_CHECK(IPackageId_get_FullName(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, MockFullName, "FullName");
        HOST_CHECK(IPackageId_get_FamilyName(Pid, &Hs) == S_OK);
        CheckHStr(&Hs, MockFamilyName, "FamilyName");

        memset(&Ver, 0, sizeof(Ver));
        HOST_CHECK(IPackageId_get_Version(Pid, &Ver) == S_OK);
        HOST_CHECK(Ver.Major == 1 && Ver.Minor == 2 && Ver.Build == 3 && Ver.Revision == 4);
        HOST_CHECK(IPackageId_get_Architecture(Pid, &Arch) == S_OK && Arch == ProcessorArchitecture_X64);
        HOST_CHECK(IPackageId_get_Name(Pid, NULL) == E_INVALIDARG);
        HOST_CHECK(IPackageId_get_Version(Pid, NULL) == E_INVALIDARG);
        IPackageId_Release(Pid);
    }

    /* 3. InstalledLocation IStorageItem::get_Path, get_Name (with trailing slash), IsOfType */
    HOST_CHECK(IPackage_get_InstalledLocation(Pkg, &Folder) == S_OK && Folder != NULL);
    HOST_CHECK(IStorageFolder_QueryInterface(Folder, &IID_IStorageItem, (void **)&Item) == S_OK && Item != NULL);
    HOST_CHECK(IStorageItem_get_Path(Item, NULL) == E_INVALIDARG);
    HOST_CHECK(IStorageItem_get_Path(Item, &Hs) == S_OK);
    CheckHStr(&Hs, MockPkgPath, "InstalledLocation.Path");
    HOST_CHECK(IStorageItem_get_Name(Item, &Hs) == S_OK);
    CheckHStr(&Hs, L"Contoso.DemoApp_1.2.3.4_x64__8wekyb3d8bbwe", "InstalledLocation.Name");
    HOST_CHECK(IStorageItem_IsOfType(Item, StorageItemTypes_Folder, &Flag) == S_OK && Flag == 1);
    HOST_CHECK(IStorageItem_IsOfType(Item, StorageItemTypes_File, &Flag) == S_OK && Flag == 0);
    HOST_CHECK(IStorageItem_IsOfType(Item, StorageItemTypes_Folder, NULL) == E_INVALIDARG);

    /* Unpackaged path fallback */
    IsPackaged = 0;
    HOST_CHECK(IStorageItem_get_Path(Item, &Hs) == S_OK);
    CheckHStr(&Hs, L"C:\\Apps\\Fallback", "Unpackaged fallback Path");

    IStorageItem_Release(Item);
    IStorageFolder_Release(Folder);
    IPackage_Release(Pkg);
    IPackageStatics_Release(Statics);

    HOST_CHECK_MSG(LiveHStrings == 0, "HSTRING leak: %d", (int)LiveHStrings);
    HOST_CHECK_MSG(LiveBlocks == 0, "heap block leak: %d", (int)LiveBlocks);
    return HOST_CHECK_DONE();
}
