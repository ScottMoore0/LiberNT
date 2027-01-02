/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify WSLg Wayland/X11 surface/SHM/input bridge and wsl.exe M5.2 CLI options
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "base/applications/lntvm/wslg_bridge.c"
#include "base/applications/wsl/wsl_parse.c"

int main(void)
{
    /* 1. WSLg Wayland/X11 surface lifecycle, SHM bounds, damage commits, and input ring */
    {
        WSLG_BRIDGE Br;
        uint32_t Sid = 0;
        WSLG_DAMAGE_RECT GoodDmg = { 10U, 20U, 100U, 80U };
        WSLG_DAMAGE_RECT OobDmg = { 750U, 0U, 100U, 50U };
        WSLG_INPUT_EVENT InEv, OutEv;

        LntVmWslgInit(&Br);

        /* Reject invalid dimensions or pixel format */
        HOST_CHECK(LntVmWslgCreateSurface(&Br, 0U, 600U, WSLG_FMT_ARGB8888, "bad", &Sid) == 0);
        HOST_CHECK(LntVmWslgCreateSurface(&Br, WSLG_MAX_WIDTH + 1U, 600U, WSLG_FMT_ARGB8888, "bad", &Sid) == 0);
        HOST_CHECK(LntVmWslgCreateSurface(&Br, 800U, 600U, 99U, "bad", &Sid) == 0);

        /* Create valid 800x600 ARGB8888 surface */
        HOST_CHECK(LntVmWslgCreateSurface(&Br, 800U, 600U, WSLG_FMT_ARGB8888, "gedit - Ubuntu", &Sid) == 1 && Sid == 1U);

        /* Commit before SHM attach fails */
        HOST_CHECK(LntVmWslgCommitDamage(&Br, Sid, &GoodDmg) == 0);

        /* Negative: undersized stride, unaligned stride, undersized SHM, and offset overflow all rejected */
        HOST_CHECK(LntVmWslgAttachShm(&Br, Sid, 0ULL, 800ULL * 600ULL * 4ULL, 800U * 4U - 4U) == 0);
        HOST_CHECK(LntVmWslgAttachShm(&Br, Sid, 0ULL, 800ULL * 600ULL * 4ULL, 800U * 4U + 1U) == 0);
        HOST_CHECK(LntVmWslgAttachShm(&Br, Sid, 0ULL, 800ULL * 600ULL * 4ULL - 1ULL, 800U * 4U) == 0);
        HOST_CHECK(LntVmWslgAttachShm(&Br, Sid, 0xFFFFFFFFFFFFF000ULL, 800ULL * 600ULL * 4ULL, 800U * 4U) == 0);

        /* Attach exact SHM buffer -> commit succeeds; out-of-bounds damage rejected */
        HOST_CHECK(LntVmWslgAttachShm(&Br, Sid, 0x10000ULL, 800ULL * 600ULL * 4ULL, 800U * 4U) == 1);
        HOST_CHECK(LntVmWslgCommitDamage(&Br, Sid, &OobDmg) == 0);
        HOST_CHECK(LntVmWslgCommitDamage(&Br, Sid, &GoodDmg) == 1);
        HOST_CHECK(Br.TotalCommits == 1ULL);

        /* Host-to-guest input event ring */
        memset(&InEv, 0, sizeof(InEv));
        InEv.Type = WSLG_INPUT_KEY;
        InEv.SurfaceId = 999U; /* nonexistent surface rejected */
        HOST_CHECK(LntVmWslgPushInput(&Br, &InEv) == 0);
        InEv.SurfaceId = Sid;
        InEv.ParamA = 30; /* Key 'A' */
        InEv.ParamB = 1;  /* Pressed */
        InEv.TimestampMs = 12345U;
        HOST_CHECK(LntVmWslgPushInput(&Br, &InEv) == 1);
        HOST_CHECK(LntVmWslgPopInput(&Br, &OutEv) == 1 && OutEv.ParamA == 30 && OutEv.TimestampMs == 12345U);

        /* Destroy surface -> further commits and inputs fail closed */
        HOST_CHECK(LntVmWslgDestroySurface(&Br, Sid) == 1);
        HOST_CHECK(LntVmWslgCommitDamage(&Br, Sid, &GoodDmg) == 0);
        HOST_CHECK(LntVmWslgPushInput(&Br, &InEv) == 0);
    }

    /* 2. wsl.exe M5.2 daily-driver CLI options (--gui, --sandbox, --smp, --memory) */
    {
        WSL_OPTIONS Opts;
        const wchar_t *ArgsOk[] = { L"wsl.exe", L"-d", L"Ubuntu-24.04", L"--gui", L"--sandbox", L"--smp", L"4", L"--memory", L"2048", L"-e", L"gedit" };
        const wchar_t *ArgsBadSmp[] = { L"wsl.exe", L"--smp", L"64" };
        const wchar_t *ArgsBadMem[] = { L"wsl.exe", L"--memory", L"64" };

        HOST_CHECK(WslParseArgs(11, ArgsOk, &Opts) == 1);
        HOST_CHECK(Opts.Action == WslActionExec && Opts.EnableGui == 1 && Opts.SandboxMode == 1);
        HOST_CHECK(Opts.VcpuCount == 4 && Opts.MemoryMb == 2048 && Opts.ExecArgIndex == 10);
        HOST_CHECK(WslParseArgs(3, ArgsBadSmp, &Opts) == 0 && Opts.Action == WslActionInvalid);
        HOST_CHECK(WslParseArgs(3, ArgsBadMem, &Opts) == 0 && Opts.Action == WslActionInvalid);
    }

    return HOST_CHECK_DONE();
}
