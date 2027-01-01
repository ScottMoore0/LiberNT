/*
 * PROJECT:     LiberNT Full-Volume Encryption API Library (fveapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     User-mode volume encryption status, unlock, and lock API backed by fvevol.sys
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <winioctl.h>
#include <string.h>
#include <stdlib.h>
#include "../../../drivers/storage/fvevol/fvevol.h"

typedef struct _FVE_HANDLE_CTX
{
    HANDLE VolumeHandle;
} FVE_HANDLE_CTX;

HRESULT WINAPI FveOpenVolumeW(PCWSTR VolumeName, BOOL NeedWriteAccess, PVOID *VolumeHandle)
{
    HANDLE h;
    FVE_HANDLE_CTX *Ctx;

    if (!VolumeName || !VolumeHandle)
        return E_INVALIDARG;
    *VolumeHandle = NULL;
    h = CreateFileW(VolumeName,
                    NeedWriteAccess ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32(GetLastError());
    Ctx = (FVE_HANDLE_CTX *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Ctx));
    if (!Ctx)
    {
        CloseHandle(h);
        return E_OUTOFMEMORY;
    }
    Ctx->VolumeHandle = h;
    *VolumeHandle = Ctx;
    return S_OK;
}

HRESULT WINAPI FveCloseVolume(PVOID VolumeHandle)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    if (!Ctx)
        return E_INVALIDARG;
    if (Ctx->VolumeHandle && Ctx->VolumeHandle != INVALID_HANDLE_VALUE)
        CloseHandle(Ctx->VolumeHandle);
    HeapFree(GetProcessHeap(), 0, Ctx);
    return S_OK;
}

HRESULT WINAPI FveGetStatusW(PVOID VolumeHandle, FVEVOL_STATUS_INFO *Status)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    DWORD Returned = 0;

    if (!Ctx || !Status)
        return E_INVALIDARG;
    if (!DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_QUERY_STATUS,
                         NULL, 0, Status, sizeof(*Status), &Returned, NULL))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}

HRESULT WINAPI FveUnlockVolumeWithPassphraseW(PVOID VolumeHandle, PCWSTR Passphrase)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    FVEVOL_HEADER Header;
    FVEVOL_UNLOCK_REQUEST Req;
    DWORD ReadBytes = 0, Returned = 0;
    char PassUtf8[256];
    int Utf8Len;
    LARGE_INTEGER Zero;

    if (!Ctx || !Passphrase || !Passphrase[0])
        return E_INVALIDARG;
    Utf8Len = WideCharToMultiByte(CP_UTF8, 0, Passphrase, -1, PassUtf8, sizeof(PassUtf8), NULL, NULL);
    if (Utf8Len <= 1)
        return E_INVALIDARG;

    Zero.QuadPart = 0;
    if (!SetFilePointerEx(Ctx->VolumeHandle, Zero, NULL, FILE_BEGIN) ||
        !ReadFile(Ctx->VolumeHandle, &Header, sizeof(Header), &ReadBytes, NULL) ||
        ReadBytes < sizeof(Header))
    {
        SecureZeroMemory(PassUtf8, sizeof(PassUtf8));
        return HRESULT_FROM_WIN32(GetLastError());
    }

    memset(&Req, 0, sizeof(Req));
    Req.KeyLength = FVEVOL_XTS_KEY_BYTES;
    if (!FveHeaderUnlockWithPassphrase(&Header, (const uint8_t *)PassUtf8, (size_t)(Utf8Len - 1), Req.MasterKey))
    {
        SecureZeroMemory(PassUtf8, sizeof(PassUtf8));
        return E_ACCESSDENIED;
    }
    SecureZeroMemory(PassUtf8, sizeof(PassUtf8));

    if (!DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_UNLOCK_KEY,
                         &Req, sizeof(Req), NULL, 0, &Returned, NULL))
    {
        SecureZeroMemory(&Req, sizeof(Req));
        return HRESULT_FROM_WIN32(GetLastError());
    }
    SecureZeroMemory(&Req, sizeof(Req));
    return S_OK;
}

HRESULT WINAPI FveLockVolume(PVOID VolumeHandle)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    DWORD Returned = 0;

    if (!Ctx)
        return E_INVALIDARG;
    if (!DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_LOCK, NULL, 0, NULL, 0, &Returned, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Reason);
    UNREFERENCED_PARAMETER(Reserved);
    return TRUE;
}
