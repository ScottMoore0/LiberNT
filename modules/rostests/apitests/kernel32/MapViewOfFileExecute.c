/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-only (https://spdx.org/licenses/GPL-3.0-only)
 * PURPOSE:     Test running code from a view of shared memory
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

#define CODE_VIEW_SIZE 0x10000

typedef INT (WINAPI *PVIEW_FUNCTION)(VOID);

static LONG CALLBACK ViewFaultHandler(PEXCEPTION_POINTERS Information)
{
    ok(FALSE, "Exception 0x%08lx at %p\n", Information->ExceptionRecord->ExceptionCode, Information->ExceptionRecord->ExceptionAddress);
    ExitThread(1);
    return EXCEPTION_CONTINUE_SEARCH;
}

static VOID WriteFunction(PBYTE Code, UINT Value)
{
#ifdef _M_ARM64
    ((PULONG)Code)[0] = 0x52800000 | (Value << 5);
    ((PULONG)Code)[1] = 0xD65F03C0;
#else
    Code[0] = 0xB8;
    CopyMemory(Code + 1, &Value, sizeof(Value));
    Code[5] = 0xC3;
#endif
}

static DWORD WINAPI RunFromView(PVOID Parameter)
{
    DWORD Access = (DWORD)(ULONG_PTR)Parameter;
    PBYTE CodeView, DataView;
    HANDLE Section;
    UINT Value;

    Section = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_EXECUTE_READWRITE, 0, CODE_VIEW_SIZE, NULL);
    CodeView = MapViewOfFile(Section, Access, 0, 0, 0);
    DataView = MapViewOfFile(Section, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0);
    ok(CodeView != NULL && DataView != NULL, "MapViewOfFile failed: %lu\n", GetLastError());
    if (CodeView != NULL && DataView != NULL)
    {
        for (Value = 1; Value <= 3; Value++)
        {
            WriteFunction(DataView, Value);
            FlushInstructionCache(GetCurrentProcess(), CodeView, 16);
            ok_int(((PVIEW_FUNCTION)CodeView)(), Value);
        }
    }

    UnmapViewOfFile(CodeView);
    UnmapViewOfFile(DataView);
    CloseHandle(Section);
    return 0;
}


static void TestVirtualProtectFromApp(void)
{
    typedef BOOL (WINAPI *PFN_VIRTUAL_PROTECT_FROM_APP)(PVOID, SIZE_T, ULONG, PULONG);
    HMODULE hKernelBase;
    PFN_VIRTUAL_PROTECT_FROM_APP pVirtualProtectFromApp;
    PVOID Mem;
    ULONG OldProtect = 0;

    hKernelBase = GetModuleHandleW(L"kernelbase.dll");
    if (!hKernelBase)
        hKernelBase = LoadLibraryW(L"kernelbase.dll");
    ok(hKernelBase != NULL, "Failed to load kernelbase.dll (%lu)\n", GetLastError());
    if (!hKernelBase)
        return;

    pVirtualProtectFromApp = (PFN_VIRTUAL_PROTECT_FROM_APP)GetProcAddress(hKernelBase, "VirtualProtectFromApp");
    ok(pVirtualProtectFromApp != NULL, "VirtualProtectFromApp not exported by kernelbase.dll\n");
    if (!pVirtualProtectFromApp)
        return;

    Mem = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ok(Mem != NULL, "VirtualAlloc failed (%lu)\n", GetLastError());
    if (!Mem)
        return;

    ok(pVirtualProtectFromApp(Mem, 4096, PAGE_READONLY, &OldProtect),
       "RW->RO failed (%lu)\n", GetLastError());
    ok_hex(OldProtect, PAGE_READWRITE);

    ok(pVirtualProtectFromApp(Mem, 4096, PAGE_READWRITE, &OldProtect),
       "RO->RW failed (%lu)\n", GetLastError());
    ok_hex(OldProtect, PAGE_READONLY);

    ok(pVirtualProtectFromApp(Mem, 4096, PAGE_EXECUTE_READ, &OldProtect),
       "RW->RX failed (%lu)\n", GetLastError());
    ok_hex(OldProtect, PAGE_READWRITE);

    SetLastError(0xdeadbeef);
    ok(!pVirtualProtectFromApp(Mem, 4096, PAGE_EXECUTE_WRITECOPY, &OldProtect),
       "PAGE_EXECUTE_WRITECOPY on private memory unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_INVALID_PARAMETER);

    SetLastError(0xdeadbeef);
    ok(!pVirtualProtectFromApp(Mem, 4096, PAGE_READONLY, NULL),
       "NULL OldProtect unexpectedly succeeded\n");
    ok_long(GetLastError(), ERROR_NOACCESS);

    VirtualFree(Mem, 0, MEM_RELEASE);
}

START_TEST(MapViewOfFileExecute)
{
    static const DWORD Access[] = { FILE_MAP_READ | FILE_MAP_EXECUTE, FILE_MAP_READ | FILE_MAP_WRITE | FILE_MAP_EXECUTE };
    PVOID Handler;
    HANDLE Thread;
    DWORD ExitCode;
    UINT i;

    Handler = AddVectoredExceptionHandler(1, ViewFaultHandler);
    for (i = 0; i < ARRAYSIZE(Access); i++)
    {
        Thread = CreateThread(NULL, 0, RunFromView, (PVOID)(ULONG_PTR)Access[i], 0, NULL);
        ok(WaitForSingleObject(Thread, 10000) == WAIT_OBJECT_0, "Access 0x%lx: the thread did not end\n", Access[i]);
        ExitCode = 2;
        GetExitCodeThread(Thread, &ExitCode);
        ok(ExitCode == 0, "Access 0x%lx: the thread ended with %lu\n", Access[i], ExitCode);
        CloseHandle(Thread);
    }
    RemoveVectoredExceptionHandler(Handler);
    TestVirtualProtectFromApp();
}
