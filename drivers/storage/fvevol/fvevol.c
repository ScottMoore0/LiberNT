/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NT volume upper-filter driver performing transparent AES-XTS-256 sector crypto
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <ntddk.h>
#include "fvevol.h"

#define FVEVOL_TAG 'evFL'

typedef struct _FVEVOL_DEVICE_EXT
{
    PDEVICE_OBJECT LowerDevice;
    KSPIN_LOCK StateLock;
    ULONG State;
    ULONG SectorSize;
    ULONGLONG DataStartSector;
    ULONGLONG VolumeSectors;
    FVE_XTS256_CTX XtsCtx;
} FVEVOL_DEVICE_EXT, *PFVEVOL_DEVICE_EXT;

static
NTSTATUS
NTAPI
FveReadCompletion(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP Irp,
    _In_opt_ PVOID Context)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    KIRQL OldIrql;
    ULONG State, SectorSize;
    FVE_XTS256_CTX LocalCtx;

    UNREFERENCED_PARAMETER(Context);

    if (Irp->PendingReturned)
        IoMarkIrpPending(Irp);

    if (NT_SUCCESS(Irp->IoStatus.Status) && Irp->IoStatus.Information > 0 && Irp->MdlAddress)
    {
        KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
        State = Ext->State;
        SectorSize = Ext->SectorSize;
        if (State == FVEVOL_STATE_UNLOCKED)
            LocalCtx = Ext->XtsCtx;
        KeReleaseSpinLock(&Ext->StateLock, OldIrql);

        if (State == FVEVOL_STATE_UNLOCKED && SectorSize != 0)
        {
            PUCHAR Buf = (PUCHAR)MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
            ULONGLONG ByteOffset = (ULONGLONG)IrpSp->Parameters.Read.ByteOffset.QuadPart;
            ULONG Bytes = (ULONG)Irp->IoStatus.Information;

            if (Buf && (ByteOffset % SectorSize) == 0 && (Bytes % SectorSize) == 0)
            {
                ULONGLONG Sector = ByteOffset / SectorSize;
                ULONG Pos;
                for (Pos = 0; Pos < Bytes; Pos += SectorSize, ++Sector)
                {
                    if (Sector >= Ext->DataStartSector)
                        FveXts256CryptSector(&LocalCtx, Sector, Buf + Pos, Buf + Pos, SectorSize, 0);
                }
            }
            RtlSecureZeroMemory(&LocalCtx, sizeof(LocalCtx));
        }
    }
    return STATUS_CONTINUE_COMPLETION;
}

#define FVEVOL_CTRL_DEVICE  L"\\Device\\FveVol"
#define FVEVOL_CTRL_SYMLINK L"\\DosDevices\\FveVol"

static PDEVICE_OBJECT FveControlDevice = NULL;

static
NTSTATUS
NTAPI
FveDispatchCreateClose(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    if (Ext->LowerDevice != NULL)
    {
        IoSkipCurrentIrpStackLocation(Irp);
        return IoCallDriver(Ext->LowerDevice, Irp);
    }
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static
NTSTATUS
NTAPI
FveDispatchPassThrough(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    if (Ext->LowerDevice == NULL)
    {
        Irp->IoStatus.Status = STATUS_INVALID_DEVICE_REQUEST;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_INVALID_DEVICE_REQUEST;
    }
    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(Ext->LowerDevice, Irp);
}

static
NTSTATUS
NTAPI
FveDispatchRead(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    KIRQL OldIrql;
    ULONG State;

    KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
    State = Ext->State;
    KeReleaseSpinLock(&Ext->StateLock, OldIrql);

    if (State == FVEVOL_STATE_LOCKED)
    {
        Irp->IoStatus.Status = STATUS_FVE_LOCKED_VOLUME;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_FVE_LOCKED_VOLUME;
    }
    if (State == FVEVOL_STATE_UNENCRYPTED)
        return FveDispatchPassThrough(DeviceObject, Irp);

    IoCopyCurrentIrpStackLocationToNext(Irp);
    IoSetCompletionRoutine(Irp, FveReadCompletion, NULL, TRUE, TRUE, TRUE);
    return IoCallDriver(Ext->LowerDevice, Irp);
}

static
NTSTATUS
NTAPI
FveDispatchWrite(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    KIRQL OldIrql;
    ULONG State, SectorSize;
    FVE_XTS256_CTX LocalCtx;

    KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
    State = Ext->State;
    SectorSize = Ext->SectorSize;
    if (State == FVEVOL_STATE_UNLOCKED)
        LocalCtx = Ext->XtsCtx;
    KeReleaseSpinLock(&Ext->StateLock, OldIrql);

    if (State == FVEVOL_STATE_LOCKED)
    {
        Irp->IoStatus.Status = STATUS_FVE_LOCKED_VOLUME;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_FVE_LOCKED_VOLUME;
    }
    if (State == FVEVOL_STATE_UNLOCKED && SectorSize != 0 && Irp->MdlAddress)
    {
        PUCHAR Buf = (PUCHAR)MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
        ULONGLONG ByteOffset = (ULONGLONG)IrpSp->Parameters.Write.ByteOffset.QuadPart;
        ULONG Bytes = IrpSp->Parameters.Write.Length;

        if (Buf && (ByteOffset % SectorSize) == 0 && (Bytes % SectorSize) == 0)
        {
            ULONGLONG Sector = ByteOffset / SectorSize;
            ULONG Pos;
            for (Pos = 0; Pos < Bytes; Pos += SectorSize, ++Sector)
            {
                if (Sector >= Ext->DataStartSector)
                    FveXts256CryptSector(&LocalCtx, Sector, Buf + Pos, Buf + Pos, SectorSize, 1);
            }
        }
        RtlSecureZeroMemory(&LocalCtx, sizeof(LocalCtx));
    }
    return FveDispatchPassThrough(DeviceObject, Irp);
}

static
NTSTATUS
NTAPI
FveDispatchDeviceControl(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    ULONG Code = IrpSp->Parameters.DeviceIoControl.IoControlCode;
    KIRQL OldIrql;

    if (Code == IOCTL_FVEVOL_QUERY_STATUS)
    {
        if (IrpSp->Parameters.DeviceIoControl.OutputBufferLength < sizeof(FVEVOL_STATUS_INFO))
        {
            Irp->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
            Irp->IoStatus.Information = 0;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_BUFFER_TOO_SMALL;
        }
        {
            FVEVOL_STATUS_INFO *Out = (FVEVOL_STATUS_INFO *)Irp->AssociatedIrp.SystemBuffer;
            KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
            Out->Version = FVEVOL_VERSION;
            Out->State = Ext->State;
            Out->SectorSize = Ext->SectorSize;
            Out->ActiveSlots = (Ext->State != FVEVOL_STATE_UNENCRYPTED) ? 1U : 0U;
            Out->DataStartSector = Ext->DataStartSector;
            Out->VolumeSectors = Ext->VolumeSectors;
            KeReleaseSpinLock(&Ext->StateLock, OldIrql);
        }
        Irp->IoStatus.Status = STATUS_SUCCESS;
        Irp->IoStatus.Information = sizeof(FVEVOL_STATUS_INFO);
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_SUCCESS;
    }
    if (Code == IOCTL_FVEVOL_UNLOCK_KEY)
    {
        FVEVOL_UNLOCK_REQUEST *Req = (FVEVOL_UNLOCK_REQUEST *)Irp->AssociatedIrp.SystemBuffer;
        if (IrpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof(FVEVOL_UNLOCK_REQUEST) ||
            Req->KeyLength != FVEVOL_XTS_KEY_BYTES)
        {
            Irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
            Irp->IoStatus.Information = 0;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_INVALID_PARAMETER;
        }
        KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
        FveXts256Init(&Ext->XtsCtx, Req->MasterKey);
        Ext->State = FVEVOL_STATE_UNLOCKED;
        KeReleaseSpinLock(&Ext->StateLock, OldIrql);
        RtlSecureZeroMemory(Req->MasterKey, sizeof(Req->MasterKey));
        Irp->IoStatus.Status = STATUS_SUCCESS;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_SUCCESS;
    }
    if (Code == IOCTL_FVEVOL_LOCK)
    {
        KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
        RtlSecureZeroMemory(&Ext->XtsCtx, sizeof(Ext->XtsCtx));
        if (Ext->State == FVEVOL_STATE_UNLOCKED)
            Ext->State = FVEVOL_STATE_LOCKED;
        KeReleaseSpinLock(&Ext->StateLock, OldIrql);
        Irp->IoStatus.Status = STATUS_SUCCESS;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_SUCCESS;
    }
    if (Code == IOCTL_FVEVOL_CRYPT_SECTOR)
    {
        FVEVOL_CRYPT_SECTOR_REQ *Req = (FVEVOL_CRYPT_SECTOR_REQ *)Irp->AssociatedIrp.SystemBuffer;
        FVE_XTS256_CTX LocalCtx;
        ULONG State;
        int Ok = 0;

        if (IrpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof(FVEVOL_CRYPT_SECTOR_REQ) ||
            IrpSp->Parameters.DeviceIoControl.OutputBufferLength < sizeof(FVEVOL_CRYPT_SECTOR_REQ) ||
            Req->DataLength == 0 || Req->DataLength > FVEVOL_SECTOR_SIZE)
        {
            Irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
            Irp->IoStatus.Information = 0;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_INVALID_PARAMETER;
        }
        KeAcquireSpinLock(&Ext->StateLock, &OldIrql);
        State = Ext->State;
        if (State == FVEVOL_STATE_UNLOCKED)
            LocalCtx = Ext->XtsCtx;
        KeReleaseSpinLock(&Ext->StateLock, OldIrql);

        if (State != FVEVOL_STATE_UNLOCKED)
        {
            Irp->IoStatus.Status = STATUS_ACCESS_DENIED;
            Irp->IoStatus.Information = 0;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_ACCESS_DENIED;
        }
        Ok = FveXts256CryptSector(&LocalCtx, Req->SectorIndex, Req->Data, Req->Data,
                                  Req->DataLength, Req->Encrypt ? 1 : 0);
        RtlSecureZeroMemory(&LocalCtx, sizeof(LocalCtx));
        Irp->IoStatus.Status = Ok ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
        Irp->IoStatus.Information = Ok ? sizeof(FVEVOL_CRYPT_SECTOR_REQ) : 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return Irp->IoStatus.Status;
    }
    return FveDispatchPassThrough(DeviceObject, Irp);
}

static
NTSTATUS
NTAPI
FveAddDevice(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PDEVICE_OBJECT PhysicalDeviceObject)
{
    PDEVICE_OBJECT FilterDevice = NULL;
    PFVEVOL_DEVICE_EXT Ext;
    NTSTATUS Status;

    Status = IoCreateDevice(DriverObject, sizeof(FVEVOL_DEVICE_EXT), NULL,
                            FILE_DEVICE_DISK, FILE_DEVICE_SECURE_OPEN, FALSE, &FilterDevice);
    if (!NT_SUCCESS(Status))
        return Status;

    Ext = (PFVEVOL_DEVICE_EXT)FilterDevice->DeviceExtension;
    RtlZeroMemory(Ext, sizeof(*Ext));
    KeInitializeSpinLock(&Ext->StateLock);
    Ext->State = FVEVOL_STATE_UNENCRYPTED;
    Ext->SectorSize = FVEVOL_SECTOR_SIZE;
    Ext->LowerDevice = IoAttachDeviceToDeviceStack(FilterDevice, PhysicalDeviceObject);
    if (!Ext->LowerDevice)
    {
        IoDeleteDevice(FilterDevice);
        return STATUS_NO_SUCH_DEVICE;
    }
    FilterDevice->Flags |= (Ext->LowerDevice->Flags & (DO_DIRECT_IO | DO_BUFFERED_IO | DO_POWER_PAGABLE));
    FilterDevice->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

static
VOID
NTAPI
FveUnload(
    _In_ PDRIVER_OBJECT DriverObject)
{
    UNICODE_STRING SymLink;
    UNREFERENCED_PARAMETER(DriverObject);
    if (FveControlDevice != NULL)
    {
        RtlInitUnicodeString(&SymLink, FVEVOL_CTRL_SYMLINK);
        IoDeleteSymbolicLink(&SymLink);
        IoDeleteDevice(FveControlDevice);
        FveControlDevice = NULL;
    }
}

NTSTATUS
NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    ULONG i;
    UNREFERENCED_PARAMETER(RegistryPath);

    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i)
        DriverObject->MajorFunction[i] = FveDispatchPassThrough;

    DriverObject->MajorFunction[IRP_MJ_CREATE] = FveDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = FveDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_READ] = FveDispatchRead;
    DriverObject->MajorFunction[IRP_MJ_WRITE] = FveDispatchWrite;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = FveDispatchDeviceControl;
    DriverObject->DriverExtension->AddDevice = FveAddDevice;
    DriverObject->DriverUnload = FveUnload;

    {
        UNICODE_STRING DevName, SymLink;
        NTSTATUS Status;
        RtlInitUnicodeString(&DevName, FVEVOL_CTRL_DEVICE);
        RtlInitUnicodeString(&SymLink, FVEVOL_CTRL_SYMLINK);
        Status = IoCreateDevice(DriverObject, sizeof(FVEVOL_DEVICE_EXT), &DevName,
                                FILE_DEVICE_DISK, FILE_DEVICE_SECURE_OPEN, FALSE, &FveControlDevice);
        if (NT_SUCCESS(Status))
        {
            PFVEVOL_DEVICE_EXT Ext = (PFVEVOL_DEVICE_EXT)FveControlDevice->DeviceExtension;
            RtlZeroMemory(Ext, sizeof(*Ext));
            KeInitializeSpinLock(&Ext->StateLock);
            Ext->State = FVEVOL_STATE_LOCKED;
            Ext->SectorSize = FVEVOL_SECTOR_SIZE;
            FveControlDevice->Flags |= DO_BUFFERED_IO;
            FveControlDevice->Flags &= ~DO_DEVICE_INITIALIZING;
            IoCreateSymbolicLink(&SymLink, &DevName);
        }
    }
    return STATUS_SUCCESS;
}
