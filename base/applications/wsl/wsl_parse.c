/*
 * PROJECT:     LiberNT Windows Subsystem for Linux CLI (wsl.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Unified WSL1 (lxcore) and WSL2 (WinHvPlatform/lntvm) CLI argument parser
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include <wchar.h>
#include "wsl_parse.h"

static int EqW(const wchar_t *a, const wchar_t *b)
{
    return a && b && wcscmp(a, b) == 0;
}

static int ParsePosIntW(const wchar_t *s, int MinVal, int MaxVal, int *Out)
{
    int Val = 0;
    if (!s || !s[0]) return 0;
    for (; *s; ++s)
    {
        if (*s < L'0' || *s > L'9') return 0;
        if (Val > (MaxVal - (*s - L'0')) / 10) return 0;
        Val = Val * 10 + (*s - L'0');
    }
    if (Val < MinVal || Val > MaxVal) return 0;
    *Out = Val;
    return 1;
}

int WslParseArgs(int argc, const wchar_t *const *argv, WSL_OPTIONS *Opts)
{
    int i;
    if (!Opts) return 0;
    memset(Opts, 0, sizeof(*Opts));
    Opts->Action = WslActionExec;
    Opts->ExecArgIndex = -1;

    for (i = 1; i < argc; ++i)
    {
        const wchar_t *arg = argv[i];
        if (EqW(arg, L"--"))
        {
            if (i + 1 < argc) Opts->ExecArgIndex = i + 1;
            break;
        }
        else if (EqW(arg, L"-l") || EqW(arg, L"--list"))
            Opts->Action = WslActionList;
        else if (EqW(arg, L"-v") || EqW(arg, L"--verbose"))
            Opts->Verbose = 1;
        else if (EqW(arg, L"--status"))
            Opts->Action = WslActionStatus;
        else if (EqW(arg, L"--version"))
            Opts->Action = WslActionVersion;
        else if (EqW(arg, L"--shutdown"))
            Opts->Action = WslActionShutdown;
        else if (EqW(arg, L"--gui"))
            Opts->EnableGui = 1;
        else if (EqW(arg, L"--no-gui"))
            Opts->EnableGui = 0;
        else if (EqW(arg, L"--sandbox"))
            Opts->SandboxMode = 1;
        else if (EqW(arg, L"--smp"))
        {
            if (i + 1 >= argc || !ParsePosIntW(argv[++i], 1, 16, &Opts->VcpuCount))
            { Opts->Action = WslActionInvalid; return 0; }
        }
        else if (EqW(arg, L"--memory"))
        {
            if (i + 1 >= argc || !ParsePosIntW(argv[++i], 128, 65536, &Opts->MemoryMb))
            { Opts->Action = WslActionInvalid; return 0; }
        }
        else if (EqW(arg, L"--help") || EqW(arg, L"-h"))
            Opts->Action = WslActionHelp;
        else if (EqW(arg, L"-d") || EqW(arg, L"--distribution"))
        {
            if (i + 1 >= argc) { Opts->Action = WslActionInvalid; return 0; }
            Opts->Distro = argv[++i];
        }
        else if (EqW(arg, L"-t") || EqW(arg, L"--terminate"))
        {
            if (i + 1 >= argc) { Opts->Action = WslActionInvalid; return 0; }
            Opts->Action = WslActionTerminate;
            Opts->Distro = argv[++i];
        }
        else if (EqW(arg, L"--set-default-version"))
        {
            if (i + 1 >= argc) { Opts->Action = WslActionInvalid; return 0; }
            ++i;
            if (EqW(argv[i], L"1")) Opts->RequestedVersion = 1;
            else if (EqW(argv[i], L"2")) Opts->RequestedVersion = 2;
            else { Opts->Action = WslActionInvalid; return 0; }
            Opts->Action = WslActionSetDefaultVersion;
        }
        else if (EqW(arg, L"-e") || EqW(arg, L"--exec"))
        {
            if (i + 1 >= argc) { Opts->Action = WslActionInvalid; return 0; }
            Opts->Action = WslActionExec;
            Opts->ExecArgIndex = i + 1;
            break;
        }
        else if (arg[0] == L'-')
        {
            Opts->Action = WslActionInvalid;
            return 0;
        }
        else
        {
            Opts->ExecArgIndex = i;
            break;
        }
    }
    return 1;
}
