/*
 * PROJECT:     LiberNT Full-Volume Encryption CLI (manage-bde.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open-standards full-volume encryption management utility backed by fveapi.dll
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include "../../../../drivers/storage/fvevol/fvevol.h"

HRESULT WINAPI FveOpenVolumeW(PCWSTR VolumeName, BOOL NeedWriteAccess, PVOID *VolumeHandle);
HRESULT WINAPI FveCloseVolume(PVOID VolumeHandle);
HRESULT WINAPI FveGetStatusW(PVOID VolumeHandle, FVEVOL_STATUS_INFO *Status);
HRESULT WINAPI FveUnlockVolumeWithPassphraseW(PVOID VolumeHandle, PCWSTR Passphrase);
HRESULT WINAPI FveLockVolume(PVOID VolumeHandle);
HRESULT WINAPI FveDecryptSectorW(PVOID VolumeHandle, ULONGLONG SectorIndex, PVOID Buffer, DWORD BufferSize);

static void FormatVolumePath(PCWSTR Arg, WCHAR Out[64])
{
    if (Arg[0] == L'\\' && Arg[1] == L'\\')
        wcsncpy(Out, Arg, 63);
    else if (Arg[0] && Arg[1] == L':')
        swprintf(Out, 64, L"\\\\.\\%c:", Arg[0]);
    else
        wcsncpy(Out, Arg, 63);
    Out[63] = L'\0';
}

int wmain(int argc, wchar_t **argv)
{
    WCHAR VolPath[64];
    PVOID Vol = NULL;
    HRESULT Hr;

    if (argc < 2)
    {
        wprintf(L"Usage: manage-bde <-status | -lock | -unlock> <Volume> [-Password <passphrase>]\n");
        return 0;
    }

    if (_wcsicmp(argv[1], L"-status") == 0 && argc >= 3)
    {
        FVEVOL_STATUS_INFO Info;
        FormatVolumePath(argv[2], VolPath);
        Hr = FveOpenVolumeW(VolPath, FALSE, &Vol);
        if (FAILED(Hr))
        {
            fwprintf(stderr, L"manage-bde: open %ls failed (0x%08lx)\n", VolPath, (unsigned long)Hr);
            return 1;
        }
        Hr = FveGetStatusW(Vol, &Info);
        FveCloseVolume(Vol);
        if (FAILED(Hr))
        {
            fwprintf(stderr, L"manage-bde: volume %ls is not FVE-protected (0x%08lx)\n", VolPath, (unsigned long)Hr);
            return 1;
        }
        wprintf(L"Volume %ls:\n  Version: %u\n  State: %ls\n  Sector Size: %u bytes\n  Active Key Slots: %u\n",
                VolPath, Info.Version,
                Info.State == FVEVOL_STATE_UNLOCKED ? L"Unlocked (AES-XTS-256)" :
                (Info.State == FVEVOL_STATE_LOCKED ? L"Locked" : L"Unencrypted"),
                Info.SectorSize, Info.ActiveSlots);
        return 0;
    }

    if (_wcsicmp(argv[1], L"-lock") == 0 && argc >= 3)
    {
        FormatVolumePath(argv[2], VolPath);
        Hr = FveOpenVolumeW(VolPath, TRUE, &Vol);
        if (FAILED(Hr)) return 1;
        Hr = FveLockVolume(Vol);
        FveCloseVolume(Vol);
        return SUCCEEDED(Hr) ? 0 : 1;
    }

    if (_wcsicmp(argv[1], L"-unlock") == 0 && argc >= 5 && _wcsicmp(argv[3], L"-Password") == 0)
    {
        FormatVolumePath(argv[2], VolPath);
        Hr = FveOpenVolumeW(VolPath, FALSE, &Vol);
        if (FAILED(Hr))
        {
            fwprintf(stderr, L"manage-bde: open %ls failed (0x%08lx)\n", VolPath, (unsigned long)Hr);
            return 1;
        }
        Hr = FveUnlockVolumeWithPassphraseW(Vol, argv[4]);
        if (SUCCEEDED(Hr))
        {
            wprintf(L"manage-bde: unlocked %ls via fvevol.sys (AES-XTS-256)\n", VolPath);
            if (argc >= 7 && _wcsicmp(argv[5], L"-VerifySector") == 0)
            {
                ULONGLONG Sec = _wcstoui64(argv[6], NULL, 10);
                char Plain[FVEVOL_SECTOR_SIZE + 1];
                memset(Plain, 0, sizeof(Plain));
                Hr = FveDecryptSectorW(Vol, Sec, Plain, FVEVOL_SECTOR_SIZE);
                if (SUCCEEDED(Hr))
                {
                    Plain[64] = '\0';
                    printf("FVE_DECRYPTED_SECTOR_%llu: %s\n", (unsigned long long)Sec, Plain);
                }
                else
                {
                    fwprintf(stderr, L"manage-bde: decrypt sector %llu failed (0x%08lx)\n", (unsigned long long)Sec, (unsigned long)Hr);
                }
            }
        }
        else
        {
            fwprintf(stderr, L"manage-bde: unlock failed (0x%08lx)\n", (unsigned long)Hr);
        }
        FveCloseVolume(Vol);
        return SUCCEEDED(Hr) ? 0 : 1;
    }

    fwprintf(stderr, L"manage-bde: invalid parameters.\n");
    return 1;
}
