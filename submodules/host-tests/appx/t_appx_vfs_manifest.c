/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify MSIX VFS path redirection, traversal rejection, AUMID, and toast activation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include <wchar.h>
#include <hostcheck.h>
#include "base/services/appxsvc/vfs.c"

int main(void)
{
    static const WCHAR PkgRoot[] = L"C:\\Program Files\\WindowsApps\\Contoso.App_1.0.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR PkgRootSlash[] = L"C:\\Program Files\\WindowsApps\\Contoso.App_1.0.0.0_x64__8wekyb3d8bbwe\\";
    WCHAR Buf[512];
    SIZE_T Req = 0;
    LONG Err;

    /* 1. Exact VFS prefix mappings (case-insensitive + slash normalization) */
    Err = AppxResolveVfsPath(PkgRoot, L"c:\\program files\\Contoso\\bin/app.dll", Buf, ARRAYSIZE(Buf), &Req);
    HOST_CHECK_MSG(Err == ERROR_SUCCESS, "ProgramFilesX64 err=%ld", (long)Err);
    HOST_CHECK(wcscmp(Buf, L"C:\\Program Files\\WindowsApps\\Contoso.App_1.0.0.0_x64__8wekyb3d8bbwe\\VFS\\ProgramFilesX64\\Contoso\\bin\\app.dll") == 0);
    HOST_CHECK(Req == wcslen(Buf) + 1);

    /* Exact buffer boundary: Req - 1 must fail with ERROR_INSUFFICIENT_BUFFER, Req must succeed */
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program Files\\Contoso\\bin\\app.dll", Buf, Req - 1, &Req);
    HOST_CHECK(Err == ERROR_INSUFFICIENT_BUFFER);
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program Files\\Contoso\\bin\\app.dll", NULL, 0, &Req);
    HOST_CHECK(Err == ERROR_INSUFFICIENT_BUFFER && Req > 0);
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program Files\\Contoso\\bin\\app.dll", Buf, Req, NULL);
    HOST_CHECK(Err == ERROR_SUCCESS);

    /* Trailing slash on PackageRoot must not double-backslash */
    Err = AppxResolveVfsPath(PkgRootSlash, L"C:\\Windows\\System32\\helper.dll", Buf, ARRAYSIZE(Buf), &Req);
    HOST_CHECK(Err == ERROR_SUCCESS);
    HOST_CHECK(wcscmp(Buf, L"C:\\Program Files\\WindowsApps\\Contoso.App_1.0.0.0_x64__8wekyb3d8bbwe\\VFS\\SystemX64\\helper.dll") == 0);

    /* More-specific prefixes beat shorter prefixes (Common Files before Program Files, System32 before Windows) */
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program Files (x86)\\Common Files\\Shared\\x.dll", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcsstr(Buf, L"\\VFS\\ProgramFilesCommonX86\\Shared\\x.dll") != NULL);

    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program Files\\Common Files\\Shared\\x.dll", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcsstr(Buf, L"\\VFS\\ProgramFilesCommonX64\\Shared\\x.dll") != NULL);

    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Windows\\SysWOW64\\legacy.dll", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcsstr(Buf, L"\\VFS\\SystemX86\\legacy.dll") != NULL);

    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Windows\\Fonts\\app.ttf", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcsstr(Buf, L"\\VFS\\Windows\\Fonts\\app.ttf") != NULL);

    Err = AppxResolveVfsPath(PkgRoot, L"C:\\ProgramData\\Contoso\\cfg.json", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcsstr(Buf, L"\\VFS\\Common AppData\\Contoso\\cfg.json") != NULL);

    /* Exact root match (empty remainder) */
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Windows", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_SUCCESS);
    HOST_CHECK(wcscmp(Buf, L"C:\\Program Files\\WindowsApps\\Contoso.App_1.0.0.0_x64__8wekyb3d8bbwe\\VFS\\Windows") == 0);

    /* Whole-segment guard: C:\Program FilesX must NOT match C:\Program Files */
    Err = AppxResolveVfsPath(PkgRoot, L"C:\\Program FilesX\\foo.dll", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_PATH_NOT_FOUND);
    Err = AppxResolveVfsPath(PkgRoot, L"D:\\Data\\file.txt", Buf, ARRAYSIZE(Buf), NULL);
    HOST_CHECK(Err == ERROR_PATH_NOT_FOUND);

    /* Security guards: reject NULL, empty, and path traversal '..' segments */
    HOST_CHECK(AppxResolveVfsPath(NULL, L"C:\\Windows\\a.dll", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(PkgRoot, NULL, Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(L"\\\\", L"C:\\Windows\\a.dll", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(PkgRoot, L"C:\\Windows\\..\\secret.ini", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(PkgRoot, L"C:\\Windows/a/../b", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(PkgRoot, L"C:\\Windows\\..", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxResolveVfsPath(L"C:\\Apps\\..\\Evil", L"C:\\Windows\\a.dll", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    /* Legitimate double-dot inside a filename is NOT a '..' segment */
    HOST_CHECK(AppxResolveVfsPath(PkgRoot, L"C:\\Windows\\a..b.txt", Buf, ARRAYSIZE(Buf), NULL) == ERROR_SUCCESS);

    /* 2. AUMID formatting & boundary checks */
    Err = AppxFormatAumid(L"Contoso.App_8wekyb3d8bbwe", L"App.Main_1", NULL, 0, &Req);
    HOST_CHECK(Err == ERROR_INSUFFICIENT_BUFFER && Req == 37);
    Err = AppxFormatAumid(L"Contoso.App_8wekyb3d8bbwe", L"App.Main_1", Buf, Req - 1, &Req);
    HOST_CHECK(Err == ERROR_INSUFFICIENT_BUFFER);
    Err = AppxFormatAumid(L"Contoso.App_8wekyb3d8bbwe", L"App.Main_1", Buf, Req, NULL);
    HOST_CHECK(Err == ERROR_SUCCESS && wcscmp(Buf, L"Contoso.App_8wekyb3d8bbwe!App.Main_1") == 0);
    HOST_CHECK(AppxFormatAumid(L"Bad!Family", L"App", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxFormatAumid(L"Contoso.App_8wekyb3d8bbwe", L"Bad App!", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);
    HOST_CHECK(AppxFormatAumid(L"Contoso.App_8wekyb3d8bbwe", L"", Buf, ARRAYSIZE(Buf), NULL) == ERROR_INVALID_PARAMETER);

    /* 3. Toast activation validation */
    HOST_CHECK(AppxValidateToastActivation(L"Contoso.App_8wekyb3d8bbwe!App", L"action=reply&id=42", 128) == TRUE);
    HOST_CHECK(AppxValidateToastActivation(L"Contoso.App_8wekyb3d8bbwe!App", NULL, 128) == TRUE);
    HOST_CHECK(AppxValidateToastActivation(L"NoBangHere", L"x", 128) == FALSE);
    HOST_CHECK(AppxValidateToastActivation(L"!LeadingBang", L"x", 128) == FALSE);
    HOST_CHECK(AppxValidateToastActivation(L"Fam!Two!Bangs", L"x", 128) == FALSE);
    HOST_CHECK(AppxValidateToastActivation(L"Fam!App", L"0123456789", 5) == FALSE);
    HOST_CHECK(AppxValidateToastActivation(L"Fam!App", L"bad\x07" L"ctrl", 128) == FALSE);

    return HOST_CHECK_DONE();
}
