/*
 * PROJECT:     LiberNT Full-Volume Encryption API Library (fveapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     User-mode volume encryption status, unlock, sector decryption, and lock API backed by fvevol.sys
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

static HANDLE OpenFveControlDevice(BOOL NeedWrite)
{
    return CreateFileW(L"\\\\.\\FveVol",
                       NeedWrite ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

static BOOL ReadHeaderAligned(HANDLE VolumeHandle, FVEVOL_HEADER *HeaderOut)
{
    BYTE SectorBuf[2048];
    LARGE_INTEGER Zero;
    DWORD ReadBytes = 0;

    Zero.QuadPart = 0;
    if (!SetFilePointerEx(VolumeHandle, Zero, NULL, FILE_BEGIN))
        return FALSE;
    if (!ReadFile(VolumeHandle, SectorBuf, sizeof(SectorBuf), &ReadBytes, NULL) ||
        ReadBytes < sizeof(FVEVOL_HEADER))
        return FALSE;
    memcpy(HeaderOut, SectorBuf, sizeof(FVEVOL_HEADER));
    return TRUE;
}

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
    FVEVOL_HEADER Header;
    DWORD Returned = 0;
    uint32_t i, Slots = 0;
    HANDLE hCtrl;

    if (!Ctx || !Status)
        return E_INVALIDARG;
    if (DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_QUERY_STATUS,
                        NULL, 0, Status, sizeof(*Status), &Returned, NULL))
    {
        return S_OK;
    }

    if (!ReadHeaderAligned(Ctx->VolumeHandle, &Header) ||
        memcmp(Header.Magic, FVEVOL_MAGIC, 8) != 0)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }

    for (i = 0; i < FVEVOL_MAX_KEYSLOTS; ++i)
    {
        if (Header.Slots[i].Type != FVEVOL_SLOT_UNUSED)
            Slots++;
    }
    memset(Status, 0, sizeof(*Status));
    Status->Version = Header.Version;
    Status->State = FVEVOL_STATE_LOCKED;
    Status->SectorSize = Header.SectorSize;
    Status->ActiveSlots = Slots;
    Status->DataStartSector = Header.DataStartSector;
    Status->VolumeSectors = Header.VolumeSectors;

    hCtrl = OpenFveControlDevice(FALSE);
    if (hCtrl != INVALID_HANDLE_VALUE)
    {
        FVEVOL_STATUS_INFO CtrlInfo;
        if (DeviceIoControl(hCtrl, IOCTL_FVEVOL_QUERY_STATUS,
                            NULL, 0, &CtrlInfo, sizeof(CtrlInfo), &Returned, NULL))
        {
            Status->State = CtrlInfo.State;
        }
        CloseHandle(hCtrl);
    }
    return S_OK;
}

HRESULT WINAPI FveUnlockVolumeWithPassphraseW(PVOID VolumeHandle, PCWSTR Passphrase)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    FVEVOL_HEADER Header;
    FVEVOL_UNLOCK_REQUEST Req;
    DWORD Returned = 0;
    char PassUtf8[256];
    int Utf8Len;
    HANDLE hCtrl;

    if (!Ctx || !Passphrase || !Passphrase[0])
        return E_INVALIDARG;
    Utf8Len = WideCharToMultiByte(CP_UTF8, 0, Passphrase, -1, PassUtf8, sizeof(PassUtf8), NULL, NULL);
    if (Utf8Len <= 1)
        return E_INVALIDARG;

    if (!ReadHeaderAligned(Ctx->VolumeHandle, &Header))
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

    if (!FveHeaderVerifyMac(&Header, Req.MasterKey))
    {
        SecureZeroMemory(&Req, sizeof(Req));
        return E_ACCESSDENIED;
    }

    if (DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_UNLOCK_KEY,
                        &Req, sizeof(Req), NULL, 0, &Returned, NULL))
    {
        SecureZeroMemory(&Req, sizeof(Req));
        return S_OK;
    }

    hCtrl = OpenFveControlDevice(TRUE);
    if (hCtrl != INVALID_HANDLE_VALUE)
    {
        BOOL Ok = DeviceIoControl(hCtrl, IOCTL_FVEVOL_UNLOCK_KEY,
                                  &Req, sizeof(Req), NULL, 0, &Returned, NULL);
        DWORD Err = Ok ? ERROR_SUCCESS : GetLastError();
        CloseHandle(hCtrl);
        SecureZeroMemory(&Req, sizeof(Req));
        return Ok ? S_OK : HRESULT_FROM_WIN32(Err);
    }

    SecureZeroMemory(&Req, sizeof(Req));
    return HRESULT_FROM_WIN32(GetLastError());
}

HRESULT WINAPI FveDecryptSectorW(PVOID VolumeHandle, ULONGLONG SectorIndex, PVOID Buffer, DWORD BufferSize)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    FVEVOL_CRYPT_SECTOR_REQ Req;
    LARGE_INTEGER Offset;
    DWORD ReadBytes = 0, Returned = 0;
    HANDLE hCtrl;

    if (!Ctx || !Buffer || BufferSize < FVEVOL_SECTOR_SIZE)
        return E_INVALIDARG;

    Offset.QuadPart = (LONGLONG)(SectorIndex * (ULONGLONG)FVEVOL_SECTOR_SIZE);
    if (!SetFilePointerEx(Ctx->VolumeHandle, Offset, NULL, FILE_BEGIN) ||
        !ReadFile(Ctx->VolumeHandle, Req.Data, FVEVOL_SECTOR_SIZE, &ReadBytes, NULL) ||
        ReadBytes != FVEVOL_SECTOR_SIZE)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    Req.SectorIndex = SectorIndex;
    Req.Encrypt = 0;
    Req.DataLength = FVEVOL_SECTOR_SIZE;

    hCtrl = OpenFveControlDevice(TRUE);
    if (hCtrl == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32(GetLastError());

    if (!DeviceIoControl(hCtrl, IOCTL_FVEVOL_CRYPT_SECTOR,
                         &Req, sizeof(Req), &Req, sizeof(Req), &Returned, NULL))
    {
        DWORD Err = GetLastError();
        CloseHandle(hCtrl);
        return HRESULT_FROM_WIN32(Err);
    }
    CloseHandle(hCtrl);
    memcpy(Buffer, Req.Data, FVEVOL_SECTOR_SIZE);
    return S_OK;
}

HRESULT WINAPI FveLockVolume(PVOID VolumeHandle)
{
    FVE_HANDLE_CTX *Ctx = (FVE_HANDLE_CTX *)VolumeHandle;
    DWORD Returned = 0;
    HANDLE hCtrl;

    if (!Ctx)
        return E_INVALIDARG;
    if (DeviceIoControl(Ctx->VolumeHandle, IOCTL_FVEVOL_LOCK, NULL, 0, NULL, 0, &Returned, NULL))
        return S_OK;
    hCtrl = OpenFveControlDevice(TRUE);
    if (hCtrl != INVALID_HANDLE_VALUE)
    {
        BOOL Ok = DeviceIoControl(hCtrl, IOCTL_FVEVOL_LOCK, NULL, 0, NULL, 0, &Returned, NULL);
        DWORD Err = Ok ? ERROR_SUCCESS : GetLastError();
        CloseHandle(hCtrl);
        return Ok ? S_OK : HRESULT_FROM_WIN32(Err);
    }
    return HRESULT_FROM_WIN32(GetLastError());
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Reason);
    UNREFERENCED_PARAMETER(Reserved);
    return TRUE;
}
