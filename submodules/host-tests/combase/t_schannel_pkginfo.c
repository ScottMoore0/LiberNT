/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify Schannel LSA SecPkgInfo matches Windows 11 24H2 capabilities and TLS 1.3 cbMaxToken
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define __LIBERNT__ 1
#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <string.h>
#include <wchar.h>
#include "dll/win32/schannel/lsamode.c"
#include <hostcheck.h>

int __cdecl ros_dbg_log(enum __wine_debug_class cls, struct __wine_debug_channel *ch, const char *name,
                        const char *fn, const int line, const char *fmt, ...)
{
    (void)cls; (void)ch; (void)name; (void)fn; (void)line; (void)fmt;
    return 1;
}
unsigned char __cdecl __wine_dbg_get_channel_flags(struct __wine_debug_channel *ch) { (void)ch; return 0; }

int main(void)
{
    const ULONG ExpectedCaps = 0x004107b3UL;
    const ULONG ExpectedMaxToken = 0x6000UL;
    ULONG PkgVersion = 0;
    ULONG TableCount = 0;
    PSECPKG_FUNCTION_TABLE Tables = NULL;
    SecPkgInfoW Info;
    NTSTATUS Status;

    Status = SpLsaModeInitialize(SECPKG_INTERFACE_VERSION_8, &PkgVersion, &Tables, &TableCount);
    HOST_CHECK_MSG(Status == STATUS_SUCCESS, "SpLsaModeInitialize failed: 0x%08x", (unsigned)Status);
    HOST_CHECK_MSG(PkgVersion == SECPKG_INTERFACE_VERSION_8, "unexpected package version %u", (unsigned)PkgVersion);
    HOST_CHECK_MSG(TableCount == 2 && Tables != NULL, "expected 2 LSA tables, got %u", (unsigned)TableCount);

    /* Table 0: Microsoft Unified Security Protocol Provider */
    memset(&Info, 0xCC, sizeof(Info));
    HOST_CHECK(Tables[0].GetInfo != NULL);
    Status = Tables[0].GetInfo(&Info);
    HOST_CHECK(Status == STATUS_SUCCESS);
    HOST_CHECK_MSG(Info.fCapabilities == ExpectedCaps, "UNISP fCapabilities=0x%08x expected 0x%08x",
                   (unsigned)Info.fCapabilities, (unsigned)ExpectedCaps);
    HOST_CHECK((Info.fCapabilities & SECPKG_FLAG_APPCONTAINER_PASSTHROUGH) != 0);
    HOST_CHECK_MSG(Info.cbMaxToken == ExpectedMaxToken, "UNISP cbMaxToken=0x%x expected 0x%x",
                   (unsigned)Info.cbMaxToken, (unsigned)ExpectedMaxToken);
    HOST_CHECK(Info.wVersion == 1 && Info.wRPCID == UNISP_RPC_ID);
    HOST_CHECK(Info.Name != NULL && wcscmp(Info.Name, UNISP_NAME_W) == 0);
    HOST_CHECK(Info.Comment != NULL && wcscmp(Info.Comment, UNISP_NAME_W) == 0);

    /* Table 1: Schannel */
    memset(&Info, 0xCC, sizeof(Info));
    HOST_CHECK(Tables[1].GetInfo != NULL);
    Status = Tables[1].GetInfo(&Info);
    HOST_CHECK(Status == STATUS_SUCCESS);
    HOST_CHECK_MSG(Info.fCapabilities == ExpectedCaps, "SCHANNEL fCapabilities=0x%08x expected 0x%08x",
                   (unsigned)Info.fCapabilities, (unsigned)ExpectedCaps);
    HOST_CHECK((Info.fCapabilities & SECPKG_FLAG_APPCONTAINER_PASSTHROUGH) != 0);
    HOST_CHECK_MSG(Info.cbMaxToken == ExpectedMaxToken, "SCHANNEL cbMaxToken=0x%x expected 0x%x",
                   (unsigned)Info.cbMaxToken, (unsigned)ExpectedMaxToken);
    HOST_CHECK(Info.wVersion == 1 && Info.wRPCID == UNISP_RPC_ID);
    HOST_CHECK(Info.Name != NULL && wcscmp(Info.Name, SCHANNEL_NAME_W) == 0);
    HOST_CHECK(Info.Comment != NULL && wcscmp(Info.Comment, L"Schannel Security Package") == 0);

    return HOST_CHECK_DONE();
}
