/*
 * PROJECT:     LiberNT Group Policy Client API (gpapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Win32 Group Policy Client API and Registry.pol application engine
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <string.h>
#include "gpapi.h"

static CRITICAL_SECTION GpMachineLock;
static CRITICAL_SECTION GpUserLock;
static BOOL GpInitialized = FALSE;

typedef struct _GP_APPLY_CTX
{
    HKEY RootKey;
} GP_APPLY_CTX;

static int GpApplyPolEntry(const GP_POL_ENTRY *Entry, void *Context)
{
    GP_APPLY_CTX *Ctx = (GP_APPLY_CTX *)Context;
    HKEY Key = NULL;
    WCHAR KeyBuf[512];
    WCHAR ValBuf[256];

    if (Entry->KeyChars == 0 || Entry->KeyChars >= ARRAYSIZE(KeyBuf) ||
        Entry->ValueChars >= ARRAYSIZE(ValBuf))
    {
        return 1;
    }
    memcpy(KeyBuf, Entry->KeyName, Entry->KeyChars * sizeof(WCHAR));
    KeyBuf[Entry->KeyChars] = L'\0';
    if (Entry->ValueChars)
        memcpy(ValBuf, Entry->ValueName, Entry->ValueChars * sizeof(WCHAR));
    ValBuf[Entry->ValueChars] = L'\0';

    if (RegCreateKeyExW(Ctx->RootKey, KeyBuf, 0, NULL, 0, KEY_SET_VALUE | KEY_WRITE, NULL, &Key, NULL) != ERROR_SUCCESS)
        return 1;

    if (Entry->Action == GpPolSetValue)
        RegSetValueExW(Key, ValBuf, 0, Entry->RegType, Entry->Data, Entry->DataSize);
    else if (Entry->Action == GpPolDeleteValue && Entry->ValueChars > 6)
        RegDeleteValueW(Key, ValBuf + 6);

    RegCloseKey(Key);
    return 1;
}

static BOOL GpApplyPolicyFile(PCWSTR Path, HKEY RootKey)
{
    HANDLE File;
    LARGE_INTEGER Size;
    BYTE *Buf;
    DWORD ReadBytes = 0;
    GP_APPLY_CTX Ctx = { RootKey };
    size_t Count = 0;
    BOOL Ok;

    File = CreateFileW(Path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File == INVALID_HANDLE_VALUE)
        return FALSE;
    if (!GetFileSizeEx(File, &Size) || Size.QuadPart < 8 || Size.QuadPart > 16 * 1024 * 1024)
    {
        CloseHandle(File);
        return FALSE;
    }
    Buf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)Size.QuadPart);
    if (!Buf)
    {
        CloseHandle(File);
        return FALSE;
    }
    Ok = ReadFile(File, Buf, (DWORD)Size.QuadPart, &ReadBytes, NULL) &&
         ReadBytes == (DWORD)Size.QuadPart &&
         GpParseRegistryPol(Buf, ReadBytes, GpApplyPolEntry, &Ctx, &Count);
    HeapFree(GetProcessHeap(), 0, Buf);
    CloseHandle(File);
    return Ok;
}

HANDLE WINAPI EnterCriticalPolicySection(BOOL bMachine)
{
    CRITICAL_SECTION *Cs = bMachine ? &GpMachineLock : &GpUserLock;
    EnterCriticalSection(Cs);
    return (HANDLE)Cs;
}

BOOL WINAPI LeaveCriticalPolicySection(HANDLE hSection)
{
    if (hSection != (HANDLE)&GpMachineLock && hSection != (HANDLE)&GpUserLock)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    LeaveCriticalSection((CRITICAL_SECTION *)hSection);
    return TRUE;
}

BOOL WINAPI RefreshPolicyEx(BOOL bMachine, DWORD dwOptions)
{
    WCHAR Path[MAX_PATH];
    HANDLE Section;

    UNREFERENCED_PARAMETER(dwOptions);
    if (!GetSystemDirectoryW(Path, ARRAYSIZE(Path)))
        return FALSE;
    lstrcatW(Path, bMachine ? L"\\GroupPolicy\\Machine\\Registry.pol" : L"\\GroupPolicy\\User\\Registry.pol");

    Section = EnterCriticalPolicySection(bMachine);
    GpApplyPolicyFile(Path, bMachine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER);
    LeaveCriticalPolicySection(Section);
    return TRUE;
}

BOOL WINAPI RefreshPolicy(BOOL bMachine)
{
    return RefreshPolicyEx(bMachine, 0);
}

BOOL WINAPI RegisterGPNotification(HANDLE hEvent, BOOL bMachine)
{
    UNREFERENCED_PARAMETER(bMachine);
    if (!hEvent || hEvent == INVALID_HANDLE_VALUE)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI UnregisterGPNotification(HANDLE hEvent)
{
    if (!hEvent || hEvent == INVALID_HANDLE_VALUE)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    return TRUE;
}

DWORD WINAPI GetAppliedGPOListW(DWORD dwFlags, LPCWSTR pMachineName, PSID pSidUser,
                                GUID *pGuidExtension, PVOID *ppGPOList)
{
    UNREFERENCED_PARAMETER(dwFlags);
    UNREFERENCED_PARAMETER(pMachineName);
    UNREFERENCED_PARAMETER(pSidUser);
    UNREFERENCED_PARAMETER(pGuidExtension);
    if (!ppGPOList)
        return ERROR_INVALID_PARAMETER;
    *ppGPOList = NULL;
    return ERROR_SUCCESS;
}

BOOL WINAPI FreeGPOListW(PVOID pGPOList)
{
    if (pGPOList)
        LocalFree(pGPOList);
    return TRUE;
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Reserved);
    if (Reason == DLL_PROCESS_ATTACH && !GpInitialized)
    {
        InitializeCriticalSection(&GpMachineLock);
        InitializeCriticalSection(&GpUserLock);
        GpInitialized = TRUE;
    }
    else if (Reason == DLL_PROCESS_DETACH && GpInitialized)
    {
        DeleteCriticalSection(&GpMachineLock);
        DeleteCriticalSection(&GpUserLock);
        GpInitialized = FALSE;
    }
    return TRUE;
}
