/*
 * PROJECT:     LiberNT NT User-Mode DLL
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Product SKU queries backed by the shared user data flags
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

#include <ntdll.h>

BOOLEAN
NTAPI
RtlIsMultiSessionSku(VOID)
{
    return SharedUserData->DbgMultiSessionSku != 0;
}

BOOLEAN
NTAPI
RtlIsMultiUsersInSessionSku(VOID)
{
    return SharedUserData->DbgMultiUsersInSessionSku != 0;
}

BOOLEAN
NTAPI
RtlIsStateSeparationEnabled(VOID)
{
    return SharedUserData->DbgStateSeparationEnabled != 0;
}

#include "win11_state.h"

ULONG
NTAPI
RtlGetSuiteMask(VOID)
{
    return SharedUserData->SuiteMask;
}

NTSTATUS
NTAPI
RtlGetPersistedStateLocation(
    _In_ PCWSTR SourceID,
    _In_opt_ PCWSTR CustomValue,
    _In_opt_ PCWSTR DefaultPath,
    _In_ ULONG StateLocationType,
    _Out_writes_bytes_to_opt_(BufferLengthIn, *BufferLengthOut) PWCHAR TargetPath,
    _In_ ULONG BufferLengthIn,
    _Out_opt_ PULONG BufferLengthOut)
{
    uint32_t Needed = 0U;
    int Rc;

    UNREFERENCED_PARAMETER(CustomValue);
    UNREFERENCED_PARAMETER(StateLocationType);

    if (!SourceID || !DefaultPath)
        return STATUS_INVALID_PARAMETER;

    Rc = RtlResolvePersistedStatePath16((const uint16_t *)DefaultPath,
                                        (uint16_t *)TargetPath,
                                        BufferLengthIn,
                                        &Needed);
    if (BufferLengthOut)
        *BufferLengthOut = Needed;

    if (Rc == RTL_PERSISTED_STATE_INVALID_PARAM)
        return STATUS_INVALID_PARAMETER;
    if (Rc == RTL_PERSISTED_STATE_BUFFER_TOO_SMALL)
        return STATUS_BUFFER_OVERFLOW;
    return STATUS_SUCCESS;
}

NTSTATUS
NTAPI
NtQueryAuxiliaryCounterFrequency(
    _Out_ PLARGE_INTEGER AuxiliaryCounterFrequency)
{
    if (!AuxiliaryCounterFrequency)
        return STATUS_INVALID_PARAMETER;
    if (!RtlQueryPerformanceFrequency(AuxiliaryCounterFrequency))
        return STATUS_NOT_SUPPORTED;
    return STATUS_SUCCESS;
}
