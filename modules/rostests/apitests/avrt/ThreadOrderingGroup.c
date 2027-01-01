/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Tests AVRT thread ordering group exports against Windows 11 behavior
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <apitest.h>

#define WIN32_NO_STATUS
#define _INC_WINDOWS
#define COM_NO_WINDOWS_H
#include <windef.h>
#include <winbase.h>
#include <avrt.h>

START_TEST(ThreadOrderingGroup)
{
    HMODULE Avrt;
    BOOL (WINAPI *pCreate)(PHANDLE, PLARGE_INTEGER, GUID *, PLARGE_INTEGER);
    BOOL (WINAPI *pCreateExA)(PHANDLE, PLARGE_INTEGER, GUID *, PLARGE_INTEGER, LPCSTR);
    BOOL (WINAPI *pCreateExW)(PHANDLE, PLARGE_INTEGER, GUID *, PLARGE_INTEGER, LPCWSTR);
    BOOL (WINAPI *pJoin)(PHANDLE, GUID *, BOOL);
    BOOL (WINAPI *pWait)(HANDLE);
    BOOL (WINAPI *pLeave)(HANDLE);
    BOOL (WINAPI *pDelete)(HANDLE);
    HANDLE Context = NULL;
    LARGE_INTEGER Period, Timeout;
    GUID GroupGuid = {0};
    BOOL Ok;

    Avrt = LoadLibraryW(L"avrt.dll");
    ok(Avrt != NULL, "LoadLibraryW(avrt.dll) failed: %lu\n", GetLastError());
    if (!Avrt)
        return;

    pCreate = (void *)GetProcAddress(Avrt, "AvRtCreateThreadOrderingGroup");
    pCreateExA = (void *)GetProcAddress(Avrt, "AvRtCreateThreadOrderingGroupExA");
    pCreateExW = (void *)GetProcAddress(Avrt, "AvRtCreateThreadOrderingGroupExW");
    pJoin = (void *)GetProcAddress(Avrt, "AvRtJoinThreadOrderingGroup");
    pWait = (void *)GetProcAddress(Avrt, "AvRtWaitOnThreadOrderingGroup");
    pLeave = (void *)GetProcAddress(Avrt, "AvRtLeaveThreadOrderingGroup");
    pDelete = (void *)GetProcAddress(Avrt, "AvRtDeleteThreadOrderingGroup");

    ok(pCreate != NULL, "missing AvRtCreateThreadOrderingGroup\n");
    ok(pCreateExA != NULL, "missing AvRtCreateThreadOrderingGroupExA\n");
    ok(pCreateExW != NULL, "missing AvRtCreateThreadOrderingGroupExW\n");
    ok(pJoin != NULL, "missing AvRtJoinThreadOrderingGroup\n");
    ok(pWait != NULL, "missing AvRtWaitOnThreadOrderingGroup\n");
    ok(pLeave != NULL, "missing AvRtLeaveThreadOrderingGroup\n");
    ok(pDelete != NULL, "missing AvRtDeleteThreadOrderingGroup\n");
    if (!pCreate || !pCreateExA || !pCreateExW || !pJoin || !pWait || !pLeave || !pDelete)
    {
        FreeLibrary(Avrt);
        return;
    }

    Period.QuadPart = 100000;
    Timeout.QuadPart = 500000;

    SetLastError(ERROR_SUCCESS);
    Ok = pCreate(&Context, &Period, &GroupGuid, &Timeout);
    ok(!Ok, "AvRtCreateThreadOrderingGroup unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pCreateExA(&Context, &Period, &GroupGuid, &Timeout, "Pro Audio");
    ok(!Ok, "AvRtCreateThreadOrderingGroupExA unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pCreateExW(&Context, &Period, &GroupGuid, &Timeout, L"Pro Audio");
    ok(!Ok, "AvRtCreateThreadOrderingGroupExW unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pJoin(&Context, &GroupGuid, FALSE);
    ok(!Ok, "AvRtJoinThreadOrderingGroup unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pWait(NULL);
    ok(!Ok, "AvRtWaitOnThreadOrderingGroup unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pLeave(NULL);
    ok(!Ok, "AvRtLeaveThreadOrderingGroup unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    SetLastError(ERROR_SUCCESS);
    Ok = pDelete(NULL);
    ok(!Ok, "AvRtDeleteThreadOrderingGroup unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_SERVICE_DISABLED);

    FreeLibrary(Avrt);
}
