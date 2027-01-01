/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Tests for kernelbase!CreateFileMapping2
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "precomp.h"

typedef HANDLE (WINAPI *PFN_CREATE_FILE_MAPPING2)(
    HANDLE File,
    PSECURITY_ATTRIBUTES SecurityAttributes,
    ULONG DesiredAccess,
    ULONG PageProtection,
    ULONG AllocationAttributes,
    ULONG64 MaximumSize,
    PCWSTR Name,
    PMEM_EXTENDED_PARAMETER ExtendedParameters,
    ULONG ParameterCount);

START_TEST(CreateFileMapping2)
{
    HMODULE hKernelBase;
    PFN_CREATE_FILE_MAPPING2 pCreateFileMapping2;
    MEM_EXTENDED_PARAMETER ExtParam;
    HANDLE hMap, hMap2;
    PUCHAR View;

    hKernelBase = GetModuleHandleW(L"kernelbase.dll");
    if (!hKernelBase)
        hKernelBase = LoadLibraryW(L"kernelbase.dll");
    ok(hKernelBase != NULL, "Failed to load kernelbase.dll (%lu)\n", GetLastError());
    if (!hKernelBase)
        return;

    pCreateFileMapping2 = (PFN_CREATE_FILE_MAPPING2)GetProcAddress(hKernelBase, "CreateFileMapping2");
    ok(pCreateFileMapping2 != NULL, "CreateFileMapping2 not exported by kernelbase.dll\n");
    if (!pCreateFileMapping2)
        return;

    /* Basic anonymous mapping + read/write view verification */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               SEC_COMMIT, 4096, NULL, NULL, 0);
    ok(hMap != NULL, "Basic CreateFileMapping2 failed (%lu)\n", GetLastError());
    ok_long(GetLastError(), ERROR_SUCCESS);
    if (hMap)
    {
        View = MapViewOfFile(hMap, FILE_MAP_WRITE, 0, 0, 4096);
        ok(View != NULL, "MapViewOfFile failed (%lu)\n", GetLastError());
        if (View)
        {
            View[0] = 0x5A;
            View[4095] = 0xA5;
            ok_int(View[0], 0x5A);
            ok_int(View[4095], 0xA5);
            UnmapViewOfFile(View);
        }
        CloseHandle(hMap);
    }

    /* AllocationAttributes == 0 defaults to SEC_COMMIT */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               0, 4096, NULL, NULL, 0);
    ok(hMap != NULL, "AllocationAttributes=0 failed (%lu)\n", GetLastError());
    ok_long(GetLastError(), ERROR_SUCCESS);
    if (hMap)
        CloseHandle(hMap);

    /* DesiredAccess == 0 derives access from PageProtection */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, 0, PAGE_READWRITE,
                               SEC_COMMIT, 4096, NULL, NULL, 0);
    ok(hMap != NULL, "DesiredAccess=0 failed (%lu)\n", GetLastError());
    ok_long(GetLastError(), ERROR_SUCCESS);
    if (hMap)
        CloseHandle(hMap);

    /* MaximumSize == 0 with INVALID_HANDLE_VALUE fails with ERROR_INVALID_PARAMETER */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               SEC_COMMIT, 0, NULL, NULL, 0);
    ok(hMap == NULL, "MaximumSize=0 unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_INVALID_PARAMETER);

    /* ParameterCount > 0 with NULL ExtendedParameters fails */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               SEC_COMMIT, 4096, NULL, NULL, 1);
    ok(hMap == NULL, "NULL ExtendedParameters with count=1 unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_INVALID_PARAMETER);

    /* Extended NUMA node 0 succeeds; invalid node 999 fails */
    ZeroMemory(&ExtParam, sizeof(ExtParam));
    ExtParam.Type = MemExtendedParameterNumaNode;
    ExtParam.ULong = 0;
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               SEC_COMMIT, 4096, NULL, &ExtParam, 1);
    ok(hMap != NULL, "NUMA node 0 failed (%lu)\n", GetLastError());
    ok_long(GetLastError(), ERROR_SUCCESS);
    if (hMap)
        CloseHandle(hMap);

    ExtParam.ULong = 999;
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_WRITE, PAGE_READWRITE,
                               SEC_COMMIT, 4096, NULL, &ExtParam, 1);
    ok(hMap == NULL, "NUMA node 999 unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_INVALID_PARAMETER);

    /* Named mapping sets ERROR_SUCCESS on create and ERROR_ALREADY_EXISTS on open */
    SetLastError(0xdeadbeef);
    hMap = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_ALL_ACCESS, PAGE_READWRITE,
                               SEC_COMMIT, 4096, L"Local\\LiberNT_ApiTest_CFM2", NULL, 0);
    ok(hMap != NULL, "Named mapping create failed (%lu)\n", GetLastError());
    ok_long(GetLastError(), ERROR_SUCCESS);
    if (hMap)
    {
        SetLastError(0xdeadbeef);
        hMap2 = pCreateFileMapping2(INVALID_HANDLE_VALUE, NULL, FILE_MAP_ALL_ACCESS, PAGE_READWRITE,
                                    SEC_COMMIT, 4096, L"Local\\LiberNT_ApiTest_CFM2", NULL, 0);
        ok(hMap2 != NULL, "Named mapping reopen failed (%lu)\n", GetLastError());
        ok_long(GetLastError(), ERROR_ALREADY_EXISTS);
        if (hMap2)
            CloseHandle(hMap2);
        CloseHandle(hMap);
    }
}
