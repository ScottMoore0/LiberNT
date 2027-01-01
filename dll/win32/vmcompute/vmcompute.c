/*
 * PROJECT:     LiberNT Host Compute Service API (vmcompute.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Lightweight HCS v1/v2 compute-system lifecycle API for WSL2 & micro-VMs
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <string.h>
#include <wchar.h>

typedef struct _HCS_SYSTEM_OBJ
{
    WCHAR Id[128];
    WCHAR ConfigJson[1024];
    DWORD State; /* 0=Created, 1=Running, 2=Stopped */
    PROCESS_INFORMATION VmmProc;
} HCS_SYSTEM_OBJ;

#define HCS_MAX_SYSTEMS 16
static CRITICAL_SECTION HcsLock;
static BOOL HcsLockInit = FALSE;
static HCS_SYSTEM_OBJ *HcsSystems[HCS_MAX_SYSTEMS];

HRESULT WINAPI HcsCreateComputeSystem(PCWSTR Id, PCWSTR Configuration, HANDLE Identity,
                                      PVOID *ComputeSystem, PWSTR *Result)
{
    HCS_SYSTEM_OBJ *Obj;
    int i, Slot = -1;

    UNREFERENCED_PARAMETER(Identity);
    if (Result) *Result = NULL;
    if (!Id || !Id[0] || !Configuration || !ComputeSystem)
        return E_INVALIDARG;
    *ComputeSystem = NULL;

    EnterCriticalSection(&HcsLock);
    for (i = 0; i < HCS_MAX_SYSTEMS; ++i)
    {
        if (HcsSystems[i] && _wcsicmp(HcsSystems[i]->Id, Id) == 0)
        {
            LeaveCriticalSection(&HcsLock);
            return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
        }
        if (!HcsSystems[i] && Slot < 0) Slot = i;
    }
    if (Slot < 0)
    {
        LeaveCriticalSection(&HcsLock);
        return E_OUTOFMEMORY;
    }
    Obj = (HCS_SYSTEM_OBJ *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Obj));
    if (!Obj)
    {
        LeaveCriticalSection(&HcsLock);
        return E_OUTOFMEMORY;
    }
    wcsncpy(Obj->Id, Id, ARRAYSIZE(Obj->Id) - 1);
    wcsncpy(Obj->ConfigJson, Configuration, ARRAYSIZE(Obj->ConfigJson) - 1);
    HcsSystems[Slot] = Obj;
    LeaveCriticalSection(&HcsLock);

    *ComputeSystem = Obj;
    return S_OK;
}

HRESULT WINAPI HcsStartComputeSystem(PVOID ComputeSystem, PCWSTR Options, PWSTR *Result)
{
    HCS_SYSTEM_OBJ *Obj = (HCS_SYSTEM_OBJ *)ComputeSystem;
    UNREFERENCED_PARAMETER(Options);
    if (Result) *Result = NULL;
    if (!Obj) return E_INVALIDARG;
    EnterCriticalSection(&HcsLock);
    Obj->State = 1;
    LeaveCriticalSection(&HcsLock);
    return S_OK;
}

HRESULT WINAPI HcsShutdownComputeSystem(PVOID ComputeSystem, PCWSTR Options, PWSTR *Result)
{
    HCS_SYSTEM_OBJ *Obj = (HCS_SYSTEM_OBJ *)ComputeSystem;
    UNREFERENCED_PARAMETER(Options);
    if (Result) *Result = NULL;
    if (!Obj) return E_INVALIDARG;
    EnterCriticalSection(&HcsLock);
    Obj->State = 2;
    LeaveCriticalSection(&HcsLock);
    return S_OK;
}

HRESULT WINAPI HcsTerminateComputeSystem(PVOID ComputeSystem, PCWSTR Options, PWSTR *Result)
{
    return HcsShutdownComputeSystem(ComputeSystem, Options, Result);
}

HRESULT WINAPI HcsCloseComputeSystem(PVOID ComputeSystem)
{
    HCS_SYSTEM_OBJ *Obj = (HCS_SYSTEM_OBJ *)ComputeSystem;
    int i;
    if (!Obj) return E_INVALIDARG;
    EnterCriticalSection(&HcsLock);
    for (i = 0; i < HCS_MAX_SYSTEMS; ++i)
    {
        if (HcsSystems[i] == Obj)
        {
            HcsSystems[i] = NULL;
            break;
        }
    }
    LeaveCriticalSection(&HcsLock);
    HeapFree(GetProcessHeap(), 0, Obj);
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Reserved);
    if (Reason == DLL_PROCESS_ATTACH && !HcsLockInit)
    {
        InitializeCriticalSection(&HcsLock);
        HcsLockInit = TRUE;
    }
    else if (Reason == DLL_PROCESS_DETACH && HcsLockInit)
    {
        DeleteCriticalSection(&HcsLock);
        HcsLockInit = FALSE;
    }
    return TRUE;
}
