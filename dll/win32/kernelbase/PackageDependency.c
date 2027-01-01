/*
 * PROJECT:     LiberNT Win32 KernelBase DLL
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows App SDK / WinUI 3 unpackaged Dynamic Dependency APIs
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef HOSTWDK_BUILD
#define WIN32_NO_STATUS
#include <windef.h>
#include <winbase.h>
#include <winnls.h>
#include <wchar.h>
#include <string.h>
#else
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#endif

typedef struct _LNT_PACKAGE_VERSION
{
    unsigned short Revision;
    unsigned short Build;
    unsigned short Minor;
    unsigned short Major;
} LNT_PACKAGE_VERSION;

typedef struct _LNT_PKG_DEP_RECORD
{
    int InUse;
    unsigned int IdNumber;
    unsigned int ProcessorArch;
    unsigned int LifetimeKind;
    unsigned long long MinVersion;
    wchar_t DependencyId[128];
    wchar_t FamilyName[128];
    wchar_t ResolvedFullName[256];
    wchar_t PackagePath[260];
} LNT_PKG_DEP_RECORD;

typedef struct _LNT_PKG_DEP_CONTEXT
{
    int InUse;
    unsigned int DepIndex;
    int Rank;
    unsigned int Options;
    void *DllCookie;
} LNT_PKG_DEP_CONTEXT;

#define LNT_MAX_PKG_DEPS 64
#define LNT_MAX_PKG_CTXS 64

static LNT_PKG_DEP_RECORD LntPkgDeps[LNT_MAX_PKG_DEPS];
static LNT_PKG_DEP_CONTEXT LntPkgCtxs[LNT_MAX_PKG_CTXS];
static unsigned int LntNextDepSeq = 1;

#ifdef HOSTWDK_BUILD
static unsigned long long PackVer(unsigned short Maj, unsigned short Min, unsigned short Bld, unsigned short Rev)
{
    return ((unsigned long long)Maj << 48) | ((unsigned long long)Min << 32) |
           ((unsigned long long)Bld << 16) | (unsigned long long)Rev;
}
#endif

static size_t WcsCopySafe(wchar_t *Dst, size_t DstCap, const wchar_t *Src)
{
    size_t i = 0;
    if (!Dst || DstCap == 0)
        return 0;
    if (Src)
    {
        while (Src[i] && i + 1 < DstCap)
        {
            Dst[i] = Src[i];
            ++i;
        }
    }
    Dst[i] = 0;
    return i;
}

static int WcsEqNoCase(const wchar_t *a, const wchar_t *b)
{
    while (*a && *b)
    {
        wchar_t ca = (*a >= 'A' && *a <= 'Z') ? (wchar_t)(*a + ('a' - 'A')) : *a;
        wchar_t cb = (*b >= 'A' && *b <= 'Z') ? (wchar_t)(*b + ('a' - 'A')) : *b;
        if (ca != cb)
            return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}

static void FormatDepId(unsigned int Seq, wchar_t Out[128])
{
    static const wchar_t Prefix[] = L"LntPkgDep-";
    static const wchar_t Hex[] = L"0123456789ABCDEF";
    size_t p = 0;
    int shift;
    while (Prefix[p])
    {
        Out[p] = Prefix[p];
        ++p;
    }
    for (shift = 28; shift >= 0; shift -= 4)
        Out[p++] = Hex[(Seq >> shift) & 0xF];
    Out[p] = 0;
}

static void FormatFullName(const wchar_t *FamilyName, unsigned long long MinVer, wchar_t Out[256])
{
    size_t p = 0;
    unsigned short maj = (unsigned short)(MinVer >> 48);
    unsigned short min = (unsigned short)(MinVer >> 32);
    unsigned short bld = (unsigned short)(MinVer >> 16);
    unsigned short rev = (unsigned short)(MinVer & 0xFFFF);
    wchar_t num[32];
    int parts[4] = { maj, min, bld, rev };
    int idx;

    /* FamilyName format: Name_PublisherId -> Name_Maj.Min.Bld.Rev_neutral__PublisherId */
    const wchar_t *under = NULL;
    const wchar_t *scan;
    for (scan = FamilyName; *scan; ++scan)
    {
        if (*scan == L'_')
            under = scan;
    }
    if (!under)
    {
        WcsCopySafe(Out, 256, FamilyName);
        return;
    }
    for (scan = FamilyName; scan < under && p + 1 < 256; ++scan)
        Out[p++] = *scan;
    if (p + 1 < 256) Out[p++] = L'_';

    for (idx = 0; idx < 4; ++idx)
    {
        int v = parts[idx], n = 0;
        if (v == 0)
        {
            num[n++] = L'0';
        }
        else
        {
            wchar_t revbuf[16];
            int r = 0;
            while (v > 0) { revbuf[r++] = (wchar_t)(L'0' + (v % 10)); v /= 10; }
            while (r > 0) num[n++] = revbuf[--r];
        }
        for (int k = 0; k < n && p + 1 < 256; ++k)
            Out[p++] = num[k];
        if (idx < 3 && p + 1 < 256)
            Out[p++] = L'.';
    }
    {
        static const wchar_t Mid[] = L"_neutral_";
        for (size_t k = 0; Mid[k] && p + 1 < 256; ++k)
            Out[p++] = Mid[k];
    }
    for (scan = under; *scan && p + 1 < 256; ++scan)
        Out[p++] = *scan;
    Out[p] = 0;
}

static int LntDepCreateCore(const wchar_t *FamilyName, unsigned long long MinVersion,
                            unsigned int Arch, unsigned int LifetimeKind,
                            const wchar_t *LifetimeArtifact, wchar_t OutId[128])
{
    int i;
    if (!FamilyName || !FamilyName[0] || !OutId)
        return 0;
    if (LifetimeKind > 2)
        return 0;
    if (LifetimeKind != 0 && (!LifetimeArtifact || !LifetimeArtifact[0]))
        return 0;

    for (i = 0; i < LNT_MAX_PKG_DEPS; ++i)
    {
        if (!LntPkgDeps[i].InUse)
        {
            LntPkgDeps[i].InUse = 1;
            LntPkgDeps[i].IdNumber = LntNextDepSeq++;
            LntPkgDeps[i].ProcessorArch = Arch;
            LntPkgDeps[i].LifetimeKind = LifetimeKind;
            LntPkgDeps[i].MinVersion = MinVersion;
            FormatDepId(LntPkgDeps[i].IdNumber, LntPkgDeps[i].DependencyId);
            WcsCopySafe(LntPkgDeps[i].FamilyName, 128, FamilyName);
            FormatFullName(FamilyName, MinVersion, LntPkgDeps[i].ResolvedFullName);
            LntPkgDeps[i].PackagePath[0] = 0;
            WcsCopySafe(OutId, 128, LntPkgDeps[i].DependencyId);
            return 1;
        }
    }
    return 0;
}

static int LntDepFindById(const wchar_t *DepId)
{
    int i;
    if (!DepId || !DepId[0])
        return -1;
    for (i = 0; i < LNT_MAX_PKG_DEPS; ++i)
    {
        if (LntPkgDeps[i].InUse && WcsEqNoCase(LntPkgDeps[i].DependencyId, DepId))
            return i;
    }
    return -1;
}

static int LntDepAddCore(const wchar_t *DepId, int Rank, unsigned int Options,
                         int *CtxIndexOut, wchar_t OutFullName[256])
{
    int idx = LntDepFindById(DepId);
    int c;
    if (idx < 0 || !CtxIndexOut)
        return 0;
    for (c = 0; c < LNT_MAX_PKG_CTXS; ++c)
    {
        if (!LntPkgCtxs[c].InUse)
        {
            LntPkgCtxs[c].InUse = 1;
            LntPkgCtxs[c].DepIndex = (unsigned int)idx;
            LntPkgCtxs[c].Rank = Rank;
            LntPkgCtxs[c].Options = Options;
            LntPkgCtxs[c].DllCookie = NULL;
            *CtxIndexOut = c;
            if (OutFullName)
                WcsCopySafe(OutFullName, 256, LntPkgDeps[idx].ResolvedFullName);
            return 1;
        }
    }
    return 0;
}

static int LntDepRemoveCore(int CtxIndex)
{
    if (CtxIndex < 0 || CtxIndex >= LNT_MAX_PKG_CTXS || !LntPkgCtxs[CtxIndex].InUse)
        return 0;
    LntPkgCtxs[CtxIndex].InUse = 0;
    return 1;
}

static int LntDepDeleteCore(const wchar_t *DepId)
{
    int idx = LntDepFindById(DepId);
    if (idx < 0)
        return 0;
    LntPkgDeps[idx].InUse = 0;
    return 1;
}

#ifndef HOSTWDK_BUILD

static SRWLOCK LntPkgDepLock = SRWLOCK_INIT;

static PWSTR DupHeapWStr(const wchar_t *Src)
{
    size_t Len = wcslen(Src);
    PWSTR Out = (PWSTR)HeapAlloc(GetProcessHeap(), 0, (Len + 1) * sizeof(WCHAR));
    if (Out)
        memcpy(Out, Src, (Len + 1) * sizeof(WCHAR));
    return Out;
}

HRESULT
WINAPI
TryCreatePackageDependency(
    _In_opt_ PSID User,
    _In_ PCWSTR PackageFamilyName,
    _In_ ULONGLONG MinVersion,
    _In_ DWORD PackageDependencyProcessorArchitectures,
    _In_ DWORD LifetimeKind,
    _In_opt_ PCWSTR LifetimeArtifact,
    _In_ DWORD Options,
    _Outptr_ PWSTR *PackageDependencyId)
{
    wchar_t DepId[128];
    int Ok;

    UNREFERENCED_PARAMETER(User);
    UNREFERENCED_PARAMETER(Options);

    if (!PackageFamilyName || !PackageFamilyName[0] || !PackageDependencyId)
        return E_INVALIDARG;
    *PackageDependencyId = NULL;

    AcquireSRWLockExclusive(&LntPkgDepLock);
    Ok = LntDepCreateCore(PackageFamilyName, MinVersion, PackageDependencyProcessorArchitectures,
                          LifetimeKind, LifetimeArtifact, DepId);
    ReleaseSRWLockExclusive(&LntPkgDepLock);
    if (!Ok)
        return E_INVALIDARG;

    *PackageDependencyId = DupHeapWStr(DepId);
    return *PackageDependencyId ? S_OK : E_OUTOFMEMORY;
}

HRESULT
WINAPI
AddPackageDependency(
    _In_ PCWSTR PackageDependencyId,
    _In_ INT32 Rank,
    _In_ DWORD Options,
    _Out_ PVOID *PackageDependencyContext,
    _Outptr_opt_result_maybenull_ PWSTR *PackageFullName)
{
    wchar_t FullName[256];
    int CtxIdx = -1;
    int Ok;

    if (!PackageDependencyId || !PackageDependencyContext)
        return E_INVALIDARG;
    *PackageDependencyContext = NULL;
    if (PackageFullName)
        *PackageFullName = NULL;

    AcquireSRWLockExclusive(&LntPkgDepLock);
    Ok = LntDepAddCore(PackageDependencyId, Rank, Options, &CtxIdx, FullName);
    ReleaseSRWLockExclusive(&LntPkgDepLock);
    if (!Ok)
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);

    *PackageDependencyContext = (PVOID)(ULONG_PTR)(CtxIdx + 1);
    if (PackageFullName)
    {
        *PackageFullName = DupHeapWStr(FullName);
        if (!*PackageFullName)
            return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT
WINAPI
RemovePackageDependency(
    _In_ PVOID PackageDependencyContext)
{
    int CtxIdx = (int)((ULONG_PTR)PackageDependencyContext) - 1;
    int Ok;

    if (!PackageDependencyContext)
        return E_INVALIDARG;
    AcquireSRWLockExclusive(&LntPkgDepLock);
    Ok = LntDepRemoveCore(CtxIdx);
    ReleaseSRWLockExclusive(&LntPkgDepLock);
    return Ok ? S_OK : E_INVALIDARG;
}

HRESULT
WINAPI
DeletePackageDependency(
    _In_ PCWSTR PackageDependencyId)
{
    int Ok;
    if (!PackageDependencyId || !PackageDependencyId[0])
        return E_INVALIDARG;
    AcquireSRWLockExclusive(&LntPkgDepLock);
    Ok = LntDepDeleteCore(PackageDependencyId);
    ReleaseSRWLockExclusive(&LntPkgDepLock);
    return Ok ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT
WINAPI
GetResolvedPackageFullNameForPackageDependency(
    _In_ PCWSTR PackageDependencyId,
    _Outptr_result_maybenull_ PWSTR *PackageFullName)
{
    wchar_t FullName[256];
    int idx;

    if (!PackageDependencyId || !PackageFullName)
        return E_INVALIDARG;
    *PackageFullName = NULL;

    AcquireSRWLockShared(&LntPkgDepLock);
    idx = LntDepFindById(PackageDependencyId);
    if (idx >= 0)
        WcsCopySafe(FullName, 256, LntPkgDeps[idx].ResolvedFullName);
    ReleaseSRWLockShared(&LntPkgDepLock);
    if (idx < 0)
        return S_OK;

    *PackageFullName = DupHeapWStr(FullName);
    return *PackageFullName ? S_OK : E_OUTOFMEMORY;
}

HRESULT
WINAPI
GetIdForPackageDependencyContext(
    _In_ PVOID PackageDependencyContext,
    _Outptr_result_maybenull_ PWSTR *PackageDependencyId)
{
    int CtxIdx = (int)((ULONG_PTR)PackageDependencyContext) - 1;
    wchar_t DepId[128];
    int Valid = 0;

    if (!PackageDependencyContext || !PackageDependencyId)
        return E_INVALIDARG;
    *PackageDependencyId = NULL;

    AcquireSRWLockShared(&LntPkgDepLock);
    if (CtxIdx >= 0 && CtxIdx < LNT_MAX_PKG_CTXS && LntPkgCtxs[CtxIdx].InUse)
    {
        unsigned int DepIdx = LntPkgCtxs[CtxIdx].DepIndex;
        if (DepIdx < LNT_MAX_PKG_DEPS && LntPkgDeps[DepIdx].InUse)
        {
            WcsCopySafe(DepId, 128, LntPkgDeps[DepIdx].DependencyId);
            Valid = 1;
        }
    }
    ReleaseSRWLockShared(&LntPkgDepLock);
    if (!Valid)
        return E_INVALIDARG;

    *PackageDependencyId = DupHeapWStr(DepId);
    return *PackageDependencyId ? S_OK : E_OUTOFMEMORY;
}

#endif /* HOSTWDK_BUILD */
