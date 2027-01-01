/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WHPX-backed lightweight Linux micro-VMM launcher
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <stdio.h>
#include <WinHvPlatform.h>
#include "lntvm.h"

int wmain(int argc, wchar_t **argv)
{
    BOOL Present = FALSE;
    UINT32 Written = 0;
    HRESULT Hr;

    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    Hr = WHvGetCapability(WHvCapabilityCodeHypervisorPresent, &Present, sizeof(Present), &Written);
    if (FAILED(Hr) || !Present)
    {
        fwprintf(stderr, L"lntvm: hardware virtualization (lntvmm.sys / VT-x or AMD-V) is not active (hr=0x%08lx).\n",
                 (unsigned long)Hr);
        return 1;
    }

    wprintf(L"lntvm: WinHvPlatform hypervisor ready.\n");
    return 0;
}
