/*
 * PROJECT:     LiberNT WFP kernel client
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     fwpkclnt.sys export surface, live WFP packet classification callout, and netio forwards
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

#include <ntddk.h>
#include "fwpkclnt_engine.h"

static KSPIN_LOCK FwpkclntLock;
static volatile LONG FwpkclntLockInit = 0;

static VOID FwpkclntEnsureInit(VOID)
{
    if (InterlockedCompareExchange(&FwpkclntLockInit, 1, 0) == 0)
    {
        KeInitializeSpinLock(&FwpkclntLock);
    }
}

NTSTATUS
NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(RegistryPath);
    FwpkclntEnsureInit();
    return STATUS_SUCCESS;
}

NTSTATUS
NTAPI
DllInitialize(
    _In_ PUNICODE_STRING RegistryPath)
{
    UNREFERENCED_PARAMETER(RegistryPath);
    FwpkclntEnsureInit();
    return STATUS_SUCCESS;
}

NTSTATUS
NTAPI
DllUnload(VOID)
{
    return STATUS_SUCCESS;
}

ULONG
NTAPI
FwpkclntClassifyIpv4Live(
    _In_reads_bytes_(Length) const UCHAR *Packet,
    _In_ ULONG Length,
    _In_ UCHAR Direction)
{
    KIRQL OldIrql;
    ULONG Action;

    if (FwpkclntGlobalTable.ActiveCount == 0U)
        return FWP_ACTION_PERMIT;

    FwpkclntEnsureInit();
    KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
    Action = FwpkclntClassifyIpv4Stateful(Packet, Length, Direction, (uint64_t)KeQueryInterruptTime());
    KeReleaseSpinLock(&FwpkclntLock, OldIrql);
    return Action;
}


ULONG
NTAPI
FwpkclntClassifyIpv6Live(
    _In_reads_bytes_(Length) const UCHAR *Packet,
    _In_ ULONG Length,
    _In_ UCHAR Direction)
{
    KIRQL OldIrql;
    ULONG Action;

    if (FwpkclntGlobalTableV6.ActiveCount == 0U)
        return FWP_ACTION_PERMIT;

    FwpkclntEnsureInit();
    KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
    Action = FwpkclntClassifyIpv6(Packet, Length, Direction);
    KeReleaseSpinLock(&FwpkclntLock, OldIrql);
    return Action;
}

NTSTATUS
NTAPI
FwpkclntControlRequest(
    _In_ ULONG IoControlCode,
    _Inout_updates_bytes_opt_(InLen > OutLen ? InLen : OutLen) PVOID Buffer,
    _In_ ULONG InLen,
    _In_ ULONG OutLen,
    _Out_ PULONG_PTR Information)
{
    KIRQL OldIrql;
    NTSTATUS Status = STATUS_INVALID_DEVICE_REQUEST;

    *Information = 0;
    FwpkclntEnsureInit();

    switch (IoControlCode)
    {
        case IOCTL_FWPKCLNT_ADD_RULE:
        {
            FWP_FILTER_RULE Rule;
            uint32_t Id = 0;

            if (!Buffer || InLen < sizeof(FWP_FILTER_RULE))
                return STATUS_INVALID_PARAMETER;
            RtlCopyMemory(&Rule, Buffer, sizeof(Rule));
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            Status = FwpkclntRegisterFilter(&Rule, &Id) ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            if (NT_SUCCESS(Status) && OutLen >= sizeof(uint32_t))
            {
                *(uint32_t *)Buffer = Id;
                *Information = sizeof(uint32_t);
            }
            return Status;
        }

        case IOCTL_FWPKCLNT_DEL_RULE_NAME:
        {
            char NameBuf[FWP_RULE_NAME_MAX];
            int Removed;

            if (!Buffer || InLen == 0)
                return STATUS_INVALID_PARAMETER;
            RtlZeroMemory(NameBuf, sizeof(NameBuf));
            RtlCopyMemory(NameBuf, Buffer, min(InLen, sizeof(NameBuf) - 1U));
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            Removed = FwpkclntRemoveFilterByName(NameBuf);
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            if (OutLen >= sizeof(uint32_t))
            {
                *(uint32_t *)Buffer = (uint32_t)Removed;
                *Information = sizeof(uint32_t);
            }
            return (Removed > 0) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
        }

        case IOCTL_FWPKCLNT_CLEAR_RULES:
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            FwpkclntClearFilters();
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            return STATUS_SUCCESS;

        case IOCTL_FWPKCLNT_GET_STATS:
            if (!Buffer || OutLen < sizeof(FWP_FILTER_STATS))
                return STATUS_BUFFER_TOO_SMALL;
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            FwpkclntGetStats((FWP_FILTER_STATS *)Buffer);
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            *Information = sizeof(FWP_FILTER_STATS);
            return STATUS_SUCCESS;

        case IOCTL_FWPKCLNT_ADD_RULE_V6:
        {
            FWP_FILTER_RULE_V6 RuleV6;
            uint32_t Id = 0;

            if (!Buffer || InLen < sizeof(FWP_FILTER_RULE_V6))
                return STATUS_INVALID_PARAMETER;
            RtlCopyMemory(&RuleV6, Buffer, sizeof(RuleV6));
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            Status = FwpkclntRegisterFilterV6(&RuleV6, &Id) ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            if (NT_SUCCESS(Status) && OutLen >= sizeof(uint32_t))
            {
                *(uint32_t *)Buffer = Id;
                *Information = sizeof(uint32_t);
            }
            return Status;
        }

        case IOCTL_FWPKCLNT_CLEAR_RULES_V6:
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            FwpkclntClearFiltersV6();
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            return STATUS_SUCCESS;

        case IOCTL_FWPKCLNT_GET_CONNTRACK_STATS:
            if (!Buffer || OutLen < sizeof(FWP_CONNTRACK_STATS))
                return STATUS_BUFFER_TOO_SMALL;
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            FwpkclntGetConntrackStats((FWP_CONNTRACK_STATS *)Buffer);
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            *Information = sizeof(FWP_CONNTRACK_STATS);
            return STATUS_SUCCESS;

        case IOCTL_FWPKCLNT_EXPIRE_CONNTRACK:
        {
            uint64_t TimeoutTicks = 600000000ULL;
            uint32_t Expired;

            if (Buffer && InLen >= sizeof(uint64_t))
                RtlCopyMemory(&TimeoutTicks, Buffer, sizeof(TimeoutTicks));
            KeAcquireSpinLock(&FwpkclntLock, &OldIrql);
            Expired = FwpkclntExpireConntrack((uint64_t)KeQueryInterruptTime(), TimeoutTicks);
            KeReleaseSpinLock(&FwpkclntLock, OldIrql);
            if (Buffer && OutLen >= sizeof(uint32_t))
            {
                *(uint32_t *)Buffer = Expired;
                *Information = sizeof(uint32_t);
            }
            return STATUS_SUCCESS;
        }

        default:
            return STATUS_INVALID_DEVICE_REQUEST;
    }
}

typedef struct _FWPSK_REDIRECT_HANDLE
{
    GUID ProviderGuid;
    ULONG Flags;
} FWPSK_REDIRECT_HANDLE, *PFWPSK_REDIRECT_HANDLE;

#define FWPSK_REDIRECT_TAG 'dRHf'

NTSTATUS
NTAPI
FwpsRedirectHandleCreate0(
    _In_ const GUID *ProviderGuid,
    _Reserved_ UINT32 Flags,
    _Out_ HANDLE *RedirectHandle)
{
    PFWPSK_REDIRECT_HANDLE Object;

    PAGED_CODE();

    if (Flags != 0) return STATUS_FWP_INVALID_PARAMETER;

    Object = ExAllocatePoolZero(NonPagedPoolNx, sizeof(*Object), FWPSK_REDIRECT_TAG);
    if (Object == NULL) return STATUS_INSUFFICIENT_RESOURCES;

    Object->ProviderGuid = *ProviderGuid;
    Object->Flags = Flags;

    *RedirectHandle = (HANDLE)Object;
    return STATUS_SUCCESS;
}

VOID
NTAPI
FwpsRedirectHandleDestroy0(
    _In_ HANDLE RedirectHandle)
{
    PAGED_CODE();

    if (RedirectHandle != NULL)
    {
        ExFreePoolWithTag(RedirectHandle, FWPSK_REDIRECT_TAG);
    }
}
