/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify Windows App SDK Dynamic Dependency creation, resolution, and lifecycle
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define HOSTWDK_BUILD 1
#include "dll/win32/kernelbase/PackageDependency.c"
#include <hostcheck.h>

int main(void)
{
    wchar_t DepId[128], FullName[256];
    int Ctx = -1;

    /* 1. Create unpackaged process-lifetime dependency for Windows App Runtime */
    HOST_CHECK(LntDepCreateCore(L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe",
                                PackVer(1, 6, 2409, 0), 0x04, 0, NULL, DepId) == 1);
    HOST_CHECK(LntDepFindById(DepId) >= 0);

    /* 2. Invalid lifetime kind or missing artifact rejected */
    HOST_CHECK(LntDepCreateCore(L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe",
                                PackVer(1, 6, 0, 0), 0x04, 1, NULL, DepId) == 0);
    HOST_CHECK(LntDepCreateCore(L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe",
                                PackVer(1, 6, 0, 0), 0x04, 9, L"x", DepId) == 0);

    /* 3. Add, resolve full name, remove context, delete dependency */
    HOST_CHECK(LntDepAddCore(DepId, 0, 0, &Ctx, FullName) == 1);
    HOST_CHECK(Ctx >= 0);
    HOST_CHECK(wcscmp(FullName, L"Microsoft.WindowsAppRuntime.1.6_1.6.2409.0_neutral__8wekyb3d8bbwe") == 0);
    HOST_CHECK(LntDepRemoveCore(Ctx) == 1);
    HOST_CHECK(LntDepRemoveCore(Ctx) == 0);
    HOST_CHECK(LntDepDeleteCore(DepId) == 1);
    HOST_CHECK(LntDepFindById(DepId) < 0);

    return HOST_CHECK_DONE();
}
