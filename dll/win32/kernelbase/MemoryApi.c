/*
 * PROJECT:     LiberNT KernelBase
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Memory API set functions exported only by KernelBase
 * COPYRIGHT:   Copyright 2026 Ahmed Arif <arif.ing@outlook.com>
 */

#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <winternl.h>

#ifdef _M_AMD64
#include <libernt/cfgtargets.h>

BOOL WINAPI
SetProcessValidCallTargetsForMappedView(HANDLE Process, PVOID VirtualAddress, SIZE_T RegionSize,
                                       ULONG NumberOfOffsets, PCFG_CALL_TARGET_INFO OffsetInformation,
                                       HANDLE Section, ULONG64 ExpectedFileOffset)
{
    ULONG Index, Processed = 0;
    MEMORY_RANGE_ENTRY Range = { VirtualAddress, RegionSize };
    CFG_CALL_TARGET_LIST_INFORMATION List = { NumberOfOffsets, 0, &Processed, OffsetInformation,
                                             Section, ExpectedFileOffset };
    NTSTATUS Status = NtSetInformationVirtualMemory(Process, VmCfgCallTargetInformation, 1, &Range, &List, sizeof(List));
    for (Index = 0; Index < Processed; ++Index)
        OffsetInformation[Index].Flags |= CFG_CALL_TARGET_PROCESSED;
    if (!NT_SUCCESS(Status))
        SetLastError(RtlNtStatusToDosError(Status));
    return NT_SUCCESS(Status);
}
#endif

static
BOOL
IsExecuteProtection(
    _In_ ULONG Protection)
{
    return (Protection & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
                          PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

PVOID
WINAPI
VirtualAllocFromApp(
    _In_opt_ PVOID BaseAddress,
    _In_ SIZE_T Size,
    _In_ ULONG AllocationType,
    _In_ ULONG Protection)
{
    if (IsExecuteProtection(Protection))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    return VirtualAlloc(BaseAddress, Size, AllocationType, Protection);
}

PVOID
WINAPI
VirtualAlloc2FromApp(
    _In_opt_ HANDLE Process,
    _In_opt_ PVOID BaseAddress,
    _In_ SIZE_T Size,
    _In_ ULONG AllocationType,
    _In_ ULONG PageProtection,
    _Inout_updates_opt_(ParameterCount) MEM_EXTENDED_PARAMETER *ExtendedParameters,
    _In_ ULONG ParameterCount)
{
    if (IsExecuteProtection(PageProtection))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    return VirtualAlloc2(Process,
                         BaseAddress,
                         Size,
                         AllocationType,
                         PageProtection,
                         ExtendedParameters,
                         ParameterCount);
}


NTSTATUS WINAPI BaseGetNamedObjectDirectory(_Out_ PHANDLE DirectoryHandle);
VOID WINAPI BasepAdjustObjectAttributesForPrivateNamespace(_Inout_ POBJECT_ATTRIBUTES ObjectAttributes);

HANDLE
WINAPI
CreateFileMapping2(
    _In_ HANDLE File,
    _In_opt_ PSECURITY_ATTRIBUTES SecurityAttributes,
    _In_ ULONG DesiredAccess,
    _In_ ULONG PageProtection,
    _In_ ULONG AllocationAttributes,
    _In_ ULONG64 MaximumSize,
    _In_opt_ PCWSTR Name,
    _Inout_updates_opt_(ParameterCount) MEM_EXTENDED_PARAMETER *ExtendedParameters,
    _In_ ULONG ParameterCount)
{
    HANDLE SectionHandle = NULL;
    OBJECT_ATTRIBUTES ObjectAttributes;
    UNICODE_STRING NameU;
    LARGE_INTEGER Size;
    PLARGE_INTEGER SizePtr = NULL;
    ULONG Access = DesiredAccess;
    ULONG AllocAttrs = AllocationAttributes ? AllocationAttributes : SEC_COMMIT;
    NTSTATUS Status;

    if (ParameterCount != 0 && !ExtendedParameters)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    switch (PageProtection)
    {
        case PAGE_READONLY:
        case PAGE_WRITECOPY:
            if (!Access)
                Access = STANDARD_RIGHTS_REQUIRED | SECTION_QUERY | SECTION_MAP_READ;
            break;
        case PAGE_READWRITE:
            if (!Access)
                Access = STANDARD_RIGHTS_REQUIRED | SECTION_QUERY | SECTION_MAP_READ | SECTION_MAP_WRITE;
            break;
        case PAGE_EXECUTE_READ:
        case PAGE_EXECUTE_WRITECOPY:
            if (!Access)
                Access = STANDARD_RIGHTS_REQUIRED | SECTION_QUERY | SECTION_MAP_READ | SECTION_MAP_EXECUTE;
            break;
        case PAGE_EXECUTE_READWRITE:
            if (!Access)
                Access = STANDARD_RIGHTS_REQUIRED | SECTION_QUERY | SECTION_MAP_READ | SECTION_MAP_WRITE | SECTION_MAP_EXECUTE;
            break;
        default:
            SetLastError(ERROR_INVALID_PARAMETER);
            return NULL;
    }

    if (File == INVALID_HANDLE_VALUE)
    {
        File = NULL;
        if (MaximumSize == 0)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return NULL;
        }
    }

    if (MaximumSize != 0)
    {
        Size.QuadPart = (LONGLONG)MaximumSize;
        SizePtr = &Size;
    }

    ObjectAttributes.Length = sizeof(ObjectAttributes);
    ObjectAttributes.RootDirectory = NULL;
    ObjectAttributes.ObjectName = NULL;
    ObjectAttributes.Attributes = OBJ_OPENIF | ((SecurityAttributes && SecurityAttributes->bInheritHandle) ? OBJ_INHERIT : 0);
    ObjectAttributes.SecurityDescriptor = SecurityAttributes ? SecurityAttributes->lpSecurityDescriptor : NULL;
    ObjectAttributes.SecurityQualityOfService = NULL;

    if (Name)
    {
        RtlInitUnicodeString(&NameU, Name);
        ObjectAttributes.ObjectName = &NameU;
        BaseGetNamedObjectDirectory(&ObjectAttributes.RootDirectory);
        BasepAdjustObjectAttributesForPrivateNamespace(&ObjectAttributes);
    }

    Status = NtCreateSectionEx(&SectionHandle,
                               Access,
                               &ObjectAttributes,
                               SizePtr,
                               PageProtection,
                               AllocAttrs,
                               File,
                               ExtendedParameters,
                               ParameterCount);
    if (Status == STATUS_OBJECT_NAME_EXISTS)
        SetLastError(ERROR_ALREADY_EXISTS);
    else
        SetLastError(RtlNtStatusToDosError(Status));

    return NT_SUCCESS(Status) ? SectionHandle : NULL;
}

HANDLE
WINAPI
CreateFileMappingFromApp(
    _In_ HANDLE hFile,
    _In_opt_ PSECURITY_ATTRIBUTES SecurityAttributes,
    _In_ ULONG PageProtection,
    _In_ ULONG64 MaximumSize,
    _In_opt_ PCWSTR Name)
{
    return CreateFileMappingW(hFile,
                              SecurityAttributes,
                              PageProtection,
                              (DWORD)(MaximumSize >> 32),
                              (DWORD)MaximumSize,
                              Name);
}

HANDLE
WINAPI
OpenFileMappingFromApp(
    _In_ ULONG DesiredAccess,
    _In_ BOOL InheritHandle,
    _In_ PCWSTR Name)
{
    return OpenFileMappingW(DesiredAccess, InheritHandle, Name);
}

PVOID
WINAPI
MapViewOfFileFromApp(
    _In_ HANDLE hFileMappingObject,
    _In_ ULONG DesiredAccess,
    _In_ ULONG64 FileOffset,
    _In_ SIZE_T NumberOfBytesToMap)
{
    return MapViewOfFile(hFileMappingObject,
                         DesiredAccess,
                         (DWORD)(FileOffset >> 32),
                         (DWORD)FileOffset,
                         NumberOfBytesToMap);
}

BOOL
WINAPI
QueryVirtualMemoryInformation(
    _In_ HANDLE Process,
    _In_ const VOID *VirtualAddress,
    _In_ WIN32_MEMORY_INFORMATION_CLASS MemoryInformationClass,
    _Out_writes_bytes_(MemoryInformationSize) PVOID MemoryInformation,
    _In_ SIZE_T MemoryInformationSize,
    _Out_opt_ PSIZE_T ReturnSize)
{
    NTSTATUS Status;

    if (MemoryInformationClass != MemoryRegionInfo)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Status = NtQueryVirtualMemory(Process,
                                  (PVOID)VirtualAddress,
                                  MemoryRegionInformation,
                                  MemoryInformation,
                                  MemoryInformationSize,
                                  ReturnSize);
    if (!NT_SUCCESS(Status))
    {
        SetLastError(RtlNtStatusToDosError(Status));
        return FALSE;
    }

    return TRUE;
}

PVOID
WINAPI
MapViewOfFile3(
    _In_ HANDLE FileMapping,
    _In_opt_ HANDLE Process,
    _In_opt_ PVOID BaseAddress,
    _In_ ULONG64 Offset,
    _In_ SIZE_T ViewSize,
    _In_ ULONG AllocationType,
    _In_ ULONG PageProtection,
    _Inout_updates_opt_(ParameterCount) MEM_EXTENDED_PARAMETER *ExtendedParameters,
    _In_ ULONG ParameterCount)
{
    LARGE_INTEGER SectionOffset;
    NTSTATUS Status;

    if (!Process)
        Process = GetCurrentProcess();

    SectionOffset.QuadPart = Offset;
    Status = NtMapViewOfSectionEx(FileMapping,
                                  Process,
                                  &BaseAddress,
                                  &SectionOffset,
                                  &ViewSize,
                                  AllocationType,
                                  PageProtection,
                                  ExtendedParameters,
                                  ParameterCount);
    if (!NT_SUCCESS(Status))
    {
        SetLastError(RtlNtStatusToDosError(Status));
        return NULL;
    }

    return BaseAddress;
}

PVOID
WINAPI
MapViewOfFile3FromApp(
    _In_ HANDLE FileMapping,
    _In_opt_ HANDLE Process,
    _In_opt_ PVOID BaseAddress,
    _In_ ULONG64 Offset,
    _In_ SIZE_T ViewSize,
    _In_ ULONG AllocationType,
    _In_ ULONG PageProtection,
    _Inout_updates_opt_(ParameterCount) MEM_EXTENDED_PARAMETER *ExtendedParameters,
    _In_ ULONG ParameterCount)
{
    if ((PageProtection & (PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    return MapViewOfFile3(FileMapping,
                          Process,
                          BaseAddress,
                          Offset,
                          ViewSize,
                          AllocationType,
                          PageProtection,
                          ExtendedParameters,
                          ParameterCount);
}

PVOID
WINAPI
MapViewOfFileNuma2(
    _In_ HANDLE FileMappingHandle,
    _In_ HANDLE ProcessHandle,
    _In_ ULONG64 Offset,
    _In_opt_ PVOID BaseAddress,
    _In_ SIZE_T ViewSize,
    _In_ ULONG AllocationType,
    _In_ ULONG PageProtection,
    _In_ ULONG PreferredNode)
{
    MEM_EXTENDED_PARAMETER Parameter = { 0 };

    if (PreferredNode == NUMA_NO_PREFERRED_NODE)
    {
        return MapViewOfFile3(FileMappingHandle,
                              ProcessHandle,
                              BaseAddress,
                              Offset,
                              ViewSize,
                              AllocationType,
                              PageProtection,
                              NULL,
                              0);
    }

    Parameter.Type = MemExtendedParameterNumaNode;
    Parameter.ULong64 = PreferredNode;
    return MapViewOfFile3(FileMappingHandle,
                          ProcessHandle,
                          BaseAddress,
                          Offset,
                          ViewSize,
                          AllocationType,
                          PageProtection,
                          &Parameter,
                          1);
}


BOOL
WINAPI
VirtualProtectFromApp(
    _In_ PVOID Address,
    _In_ SIZE_T Size,
    _In_ ULONG NewProtection,
    _Out_ PULONG OldProtection)
{
    return VirtualProtect(Address, Size, NewProtection, OldProtection);
}

BOOL
WINAPI
UnmapViewOfFile2(
    _In_ HANDLE Process,
    _In_ PVOID BaseAddress,
    _In_ ULONG UnmapFlags)
{
    NTSTATUS Status;

    Status = NtUnmapViewOfSectionEx(Process, BaseAddress, UnmapFlags);
    if (!NT_SUCCESS(Status))
    {
        SetLastError(RtlNtStatusToDosError(Status));
        return FALSE;
    }

    return TRUE;
}
