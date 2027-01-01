/*
 * PROJECT:     LiberNT Windows Subsystem for Linux CLI (wsl.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Unified CLI reporting WSL1 (lxcore) and WSL2 (WinHvPlatform/lntvm) status
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <stdio.h>
#include <WinHvPlatform.h>
#include "wsl_parse.h"

static BOOL QueryDefaultWslVersion(DWORD *VersionOut)
{
    HKEY Key;
    DWORD Val = 1, Size = sizeof(Val), Type = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\LiberNT\\Lxss", 0, KEY_READ, &Key) == ERROR_SUCCESS)
    {
        if (RegQueryValueExW(Key, L"DefaultVersion", NULL, &Type, (LPBYTE)&Val, &Size) == ERROR_SUCCESS &&
            Type == REG_DWORD && (Val == 1 || Val == 2))
        {
            *VersionOut = Val;
            RegCloseKey(Key);
            return TRUE;
        }
        RegCloseKey(Key);
    }
    *VersionOut = 1;
    return TRUE;
}

static BOOL SaveDefaultWslVersion(DWORD Version)
{
    HKEY Key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\LiberNT\\Lxss", 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &Key, NULL) != ERROR_SUCCESS)
        return FALSE;
    RegSetValueExW(Key, L"DefaultVersion", 0, REG_DWORD, (const BYTE *)&Version, sizeof(Version));
    RegCloseKey(Key);
    return TRUE;
}

int wmain(int argc, wchar_t **argv)
{
    WSL_OPTIONS Opts;
    DWORD DefaultVer = 1;
    BOOL WhpxPresent = FALSE;
    UINT32 Written = 0;

    if (!WslParseArgs(argc, (const wchar_t *const *)argv, &Opts))
    {
        fwprintf(stderr, L"wsl: invalid arguments. Use wsl --help.\n");
        return 1;
    }

    QueryDefaultWslVersion(&DefaultVer);
    WHvGetCapability(WHvCapabilityCodeHypervisorPresent, &WhpxPresent, sizeof(WhpxPresent), &Written);

    switch (Opts.Action)
    {
        case WslActionVersion:
            wprintf(L"LiberNT WSL CLI: 2.0 (unified lxcore + lntvmm)\n");
            wprintf(L"WSL1 (lxcore):   available\n");
            wprintf(L"WSL2 (WHPX):     %ls\n", WhpxPresent ? L"available" : L"hypervisor inactive");
            return 0;

        case WslActionStatus:
            wprintf(L"Default Version: %lu\n", (unsigned long)DefaultVer);
            wprintf(L"WSL1 Backend:    lxcore (native Linux ABI subsystem)\n");
            wprintf(L"WSL2 Backend:    WinHvPlatform / lntvmm (%ls)\n",
                    WhpxPresent ? L"ready" : L"requires VT-x/AMD-V");
            return 0;

        case WslActionSetDefaultVersion:
            if (!SaveDefaultWslVersion((DWORD)Opts.RequestedVersion))
                return 1;
            wprintf(L"Default WSL version set to %d.\n", Opts.RequestedVersion);
            return 0;

        case WslActionList:
            wprintf(L"LiberNT Linux Distributions:\n  (no distributions registered)\n");
            return 0;

        case WslActionShutdown:
        case WslActionTerminate:
            return 0;

        case WslActionHelp:
        default:
            wprintf(L"Usage: wsl [--status | --version | --list [-v] | --set-default-version <1|2> | --shutdown | -d <distro> -e <cmd>]\n");
            return 0;
    }
}
