/*
 * PROJECT:     LiberNT Windows Subsystem for Linux CLI (wsl.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Unified WSL1 (lxcore) and WSL2 (WinHvPlatform/lntvm) CLI parser
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LIBERNT_WSL_PARSE_H_
#define _LIBERNT_WSL_PARSE_H_

typedef enum _WSL_ACTION
{
    WslActionExec = 0,
    WslActionList,
    WslActionStatus,
    WslActionVersion,
    WslActionSetDefaultVersion,
    WslActionShutdown,
    WslActionTerminate,
    WslActionHelp,
    WslActionInvalid
} WSL_ACTION;

typedef struct _WSL_OPTIONS
{
    WSL_ACTION Action;
    int Verbose;
    int RequestedVersion; /* 0=default, 1=WSL1 (lxcore), 2=WSL2 (lntvm) */
    const wchar_t *Distro;
    int EnableGui;
    int SandboxMode;
    int VcpuCount;
    int MemoryMb;
    int ExecArgIndex;
} WSL_OPTIONS;

int WslParseArgs(int argc, const wchar_t *const *argv, WSL_OPTIONS *Opts);

#endif /* _LIBERNT_WSL_PARSE_H_ */
