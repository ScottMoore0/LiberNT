/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify unified wsl.exe CLI parser for WSL1/WSL2 options
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "base/applications/wsl/wsl_parse.c"
#include <hostcheck.h>

int main(void)
{
    WSL_OPTIONS Opts;
    {
        const wchar_t *av[] = { L"wsl", L"--list", L"--verbose" };
        HOST_CHECK(WslParseArgs(3, av, &Opts) == 1 && Opts.Action == WslActionList && Opts.Verbose == 1);
    }
    {
        const wchar_t *av[] = { L"wsl", L"--set-default-version", L"2" };
        HOST_CHECK(WslParseArgs(3, av, &Opts) == 1 && Opts.Action == WslActionSetDefaultVersion && Opts.RequestedVersion == 2);
    }
    {
        const wchar_t *av[] = { L"wsl", L"--set-default-version", L"3" };
        HOST_CHECK(WslParseArgs(3, av, &Opts) == 0 && Opts.Action == WslActionInvalid);
    }
    {
        const wchar_t *av[] = { L"wsl", L"-d", L"Ubuntu", L"-e", L"/bin/sh", L"-c", L"uname -a" };
        HOST_CHECK(WslParseArgs(7, av, &Opts) == 1 && Opts.Action == WslActionExec);
        HOST_CHECK(Opts.Distro && wcscmp(Opts.Distro, L"Ubuntu") == 0 && Opts.ExecArgIndex == 4);
    }
    {
        const wchar_t *av[] = { L"wsl", L"--status" };
        HOST_CHECK(WslParseArgs(2, av, &Opts) == 1 && Opts.Action == WslActionStatus);
    }
    return HOST_CHECK_DONE();
}
