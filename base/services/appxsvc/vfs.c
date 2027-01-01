/*
 * PROJECT:     LiberNT AppX Deployment Service
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     MSIX Virtual File System (VFS) path redirection, AUMID, and toast activation helpers
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <wctype.h>
#include <wchar.h>
#include <windef.h>
#include <winerror.h>

typedef struct _APPX_VFS_MAPPING
{
    PCWSTR LogicalPrefix;
    PCWSTR VfsToken;
} APPX_VFS_MAPPING;

static const APPX_VFS_MAPPING AppxVfsMappings[] =
{
    { L"C:\\Program Files (x86)\\Common Files", L"ProgramFilesCommonX86" },
    { L"C:\\Program Files\\Common Files",       L"ProgramFilesCommonX64" },
    { L"C:\\Program Files (x86)",               L"ProgramFilesX86" },
    { L"C:\\Program Files",                     L"ProgramFilesX64" },
    { L"C:\\Windows\\System32",                 L"SystemX64" },
    { L"C:\\Windows\\SysWOW64",                 L"SystemX86" },
    { L"C:\\Windows",                           L"Windows" },
    { L"C:\\ProgramData",                       L"Common AppData" },
};

static BOOL
AppxIsSep(
    _In_ WCHAR Ch)
{
    return Ch == L'\\' || Ch == L'/';
}

static BOOL
AppxHasDotDotSegment(
    _In_ PCWSTR Path)
{
    PCWSTR P = Path;

    while (*P)
    {
        PCWSTR Start = P;
        SIZE_T SegLen;
        while (*P && !AppxIsSep(*P))
            P++;
        SegLen = (SIZE_T)(P - Start);
        if (SegLen == 2 && Start[0] == L'.' && Start[1] == L'.')
            return TRUE;
        while (*P && AppxIsSep(*P))
            P++;
    }
    return FALSE;
}

static BOOL
AppxMatchPrefixSegment(
    _In_ PCWSTR Path,
    _In_ PCWSTR Prefix,
    _Out_ PCWSTR *Remainder)
{
    PCWSTR P = Path;
    PCWSTR Q = Prefix;

    while (*Q)
    {
        WCHAR Cp = *P;
        WCHAR Cq = *Q;
        if (!Cp)
            return FALSE;
        if (AppxIsSep(Cp) && AppxIsSep(Cq))
        {
            P++;
            Q++;
            continue;
        }
        if (towlower(Cp) != towlower(Cq))
            return FALSE;
        P++;
        Q++;
    }
    if (*P != 0 && !AppxIsSep(*P))
        return FALSE;
    while (*P && AppxIsSep(*P))
        P++;
    *Remainder = P;
    return TRUE;
}

static BOOL
AppxIsValidAppId(
    _In_ PCWSTR AppId)
{
    SIZE_T Len = 0;

    if (!AppId || !*AppId)
        return FALSE;
    while (AppId[Len])
    {
        WCHAR Ch = AppId[Len];
        BOOL Ok = (Ch >= L'0' && Ch <= L'9') ||
                  (Ch >= L'a' && Ch <= L'z') ||
                  (Ch >= L'A' && Ch <= L'Z') ||
                  Ch == L'.' || Ch == L'-' || Ch == L'_';
        if (!Ok)
            return FALSE;
        Len++;
        if (Len > 64)
            return FALSE;
    }
    return TRUE;
}

/*
 * Resolves a logical Windows path into its MSIX package VFS location:
 *   <PackageRoot>\VFS\<Token>\<Remainder>
 * Returns ERROR_SUCCESS on match, ERROR_PATH_NOT_FOUND if no VFS prefix applies,
 * ERROR_INVALID_PARAMETER on invalid/traversal inputs, or ERROR_INSUFFICIENT_BUFFER.
 */
LONG
AppxResolveVfsPath(
    _In_ PCWSTR PackageRoot,
    _In_ PCWSTR LogicalPath,
    _Out_writes_opt_(OutCch) PWSTR OutPath,
    _In_ SIZE_T OutCch,
    _Out_opt_ SIZE_T *RequiredCch)
{
    SIZE_T Index, RootLen, TokenLen, RemLen, TotalCch;
    PCWSTR Remainder = NULL;
    PCWSTR Token = NULL;
    PWSTR Cursor;

    if (RequiredCch)
        *RequiredCch = 0;
    if (!PackageRoot || !*PackageRoot || !LogicalPath || !*LogicalPath)
        return ERROR_INVALID_PARAMETER;
    if (AppxHasDotDotSegment(PackageRoot) || AppxHasDotDotSegment(LogicalPath))
        return ERROR_INVALID_PARAMETER;

    for (Index = 0; Index < ARRAYSIZE(AppxVfsMappings); Index++)
    {
        if (AppxMatchPrefixSegment(LogicalPath, AppxVfsMappings[Index].LogicalPrefix, &Remainder))
        {
            Token = AppxVfsMappings[Index].VfsToken;
            break;
        }
    }
    if (!Token)
        return ERROR_PATH_NOT_FOUND;

    RootLen = wcslen(PackageRoot);
    while (RootLen > 0 && AppxIsSep(PackageRoot[RootLen - 1]))
        RootLen--;
    if (!RootLen)
        return ERROR_INVALID_PARAMETER;

    TokenLen = wcslen(Token);
    RemLen = wcslen(Remainder);

    /* <Root>\VFS\<Token>[\<Remainder>]\0 */
    TotalCch = RootLen + 5 + TokenLen + (RemLen ? (1 + RemLen) : 0) + 1;
    if (RequiredCch)
        *RequiredCch = TotalCch;
    if (!OutPath || OutCch < TotalCch)
        return ERROR_INSUFFICIENT_BUFFER;

    Cursor = OutPath;
    memcpy(Cursor, PackageRoot, RootLen * sizeof(WCHAR));
    Cursor += RootLen;
    memcpy(Cursor, L"\\VFS\\", 5 * sizeof(WCHAR));
    Cursor += 5;
    memcpy(Cursor, Token, TokenLen * sizeof(WCHAR));
    Cursor += TokenLen;
    if (RemLen)
    {
        *Cursor++ = L'\\';
        for (Index = 0; Index < RemLen; Index++)
            Cursor[Index] = (Remainder[Index] == L'/') ? L'\\' : Remainder[Index];
        Cursor += RemLen;
    }
    *Cursor = 0;
    return ERROR_SUCCESS;
}

LONG
AppxFormatAumid(
    _In_ PCWSTR PackageFamilyName,
    _In_ PCWSTR ApplicationId,
    _Out_writes_opt_(OutCch) PWSTR OutAumid,
    _In_ SIZE_T OutCch,
    _Out_opt_ SIZE_T *RequiredCch)
{
    SIZE_T FamLen, AppLen, TotalCch;

    if (RequiredCch)
        *RequiredCch = 0;
    if (!PackageFamilyName || !*PackageFamilyName || !AppxIsValidAppId(ApplicationId))
        return ERROR_INVALID_PARAMETER;
    if (wcschr(PackageFamilyName, L'!') != NULL)
        return ERROR_INVALID_PARAMETER;

    FamLen = wcslen(PackageFamilyName);
    AppLen = wcslen(ApplicationId);
    TotalCch = FamLen + 1 + AppLen + 1;
    if (RequiredCch)
        *RequiredCch = TotalCch;
    if (!OutAumid || OutCch < TotalCch)
        return ERROR_INSUFFICIENT_BUFFER;

    memcpy(OutAumid, PackageFamilyName, FamLen * sizeof(WCHAR));
    OutAumid[FamLen] = L'!';
    memcpy(OutAumid + FamLen + 1, ApplicationId, (AppLen + 1) * sizeof(WCHAR));
    return ERROR_SUCCESS;
}

BOOL
AppxValidateToastActivation(
    _In_ PCWSTR Aumid,
    _In_opt_ PCWSTR Arguments,
    _In_ SIZE_T MaxArgCch)
{
    PCWSTR Bang;
    SIZE_T Index;

    if (!Aumid || !*Aumid)
        return FALSE;
    Bang = wcschr(Aumid, L'!');
    if (!Bang || Bang == Aumid || wcschr(Bang + 1, L'!') != NULL)
        return FALSE;
    if (!AppxIsValidAppId(Bang + 1))
        return FALSE;

    if (Arguments)
    {
        for (Index = 0; Arguments[Index]; Index++)
        {
            WCHAR Ch = Arguments[Index];
            if (Index >= MaxArgCch)
                return FALSE;
            if (Ch < 0x20 && Ch != L'\t' && Ch != L'\r' && Ch != L'\n')
                return FALSE;
        }
    }
    return TRUE;
}
