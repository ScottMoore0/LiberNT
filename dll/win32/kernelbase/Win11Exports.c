/*
 * PROJECT:     LiberNT KernelBase
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows 11 24H2 exported APIs (MachineTypeAttributes, BadMemory, ShortNames, ConPTY, GP)
 */

#include <windows.h>
#include <winternl.h>
#include "Win11Apis.h"

static KB_BAD_MEMORY_TABLE g_BadMemoryTable;
static SRWLOCK g_BadMemoryLock = SRWLOCK_INIT;

static USHORT KbGetRuntimeHostMachine(VOID)
{
    SYSTEM_INFO Si;
    GetNativeSystemInfo(&Si);
    if (Si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64)
        return KB_IMAGE_FILE_MACHINE_AMD64;
    if (Si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64)
        return KB_IMAGE_FILE_MACHINE_ARM64;
    return KB_IMAGE_FILE_MACHINE_I386;
}

HRESULT WINAPI
GetMachineTypeAttributes(
    _In_ USHORT Machine,
    _Out_ MACHINE_ATTRIBUTES *MachineTypeAttributes)
{
    uint32_t Attrs = 0U;
    if (!MachineTypeAttributes)
        return E_POINTER;

    KbQueryMachineTypeAttributes(KbGetRuntimeHostMachine(), Machine, &Attrs);
    *MachineTypeAttributes = (MACHINE_ATTRIBUTES)Attrs;
    return S_OK;
}

BOOL WINAPI
GetMemoryErrorHandlingCapabilities(
    _Out_ PULONG Capabilities)
{
    if (!Capabilities)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *Capabilities = 0UL;
    return TRUE;
}

PVOID WINAPI
RegisterBadMemoryNotification(
    _In_ PBAD_MEMORY_CALLBACK_ROUTINE Callback)
{
    uint32_t Token;
    if (!Callback)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    AcquireSRWLockExclusive(&g_BadMemoryLock);
    Token = KbBadMemoryRegister(&g_BadMemoryTable, (uintptr_t)Callback);
    ReleaseSRWLockExclusive(&g_BadMemoryLock);

    if (Token == 0U)
    {
        SetLastError(ERROR_OUTOFMEMORY);
        return NULL;
    }
    return (PVOID)(uintptr_t)Token;
}

BOOL WINAPI
UnregisterBadMemoryNotification(
    _In_ PVOID RegistrationHandle)
{
    int Ok;
    uintptr_t Raw = (uintptr_t)RegistrationHandle;
    if (Raw == 0U || Raw > KB_BAD_MEMORY_MAX_SLOTS)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    AcquireSRWLockExclusive(&g_BadMemoryLock);
    Ok = KbBadMemoryUnregister(&g_BadMemoryTable, (uint32_t)Raw);
    ReleaseSRWLockExclusive(&g_BadMemoryLock);

    if (!Ok)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI
AreShortNamesEnabled(
    _In_ HANDLE Handle,
    _Out_ BOOL *Enabled)
{
    if (!Enabled || Handle == NULL || Handle == INVALID_HANDLE_VALUE)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *Enabled = TRUE;
    return TRUE;
}

DWORD WINAPI
CheckGroupPolicyEnabled(
    _In_ PCWSTR PolicyName,
    _Out_ BOOL *Enabled)
{
    if (!PolicyName || !Enabled)
        return ERROR_INVALID_PARAMETER;
    *Enabled = FALSE;
    return ERROR_SUCCESS;
}

HRESULT WINAPI
ReleasePseudoConsole(
    _In_ HANDLE hPC)
{
    if (!hPC || hPC == INVALID_HANDLE_VALUE)
        return E_INVALIDARG;
    return S_OK;
}
