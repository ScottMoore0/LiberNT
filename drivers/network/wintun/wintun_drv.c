/*
 * PROJECT:     LiberNT WireGuard Virtual TUN Adapter (wintun.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Kernel device driver exposing Wintun SPSC rings and WireGuard Type 4 AEAD IOCTLs
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <ntddk.h>
#include "wintun_ring.h"
#include "wintun_wg.h"

#define WINTUN_DEVICE_NAME   L"\\Device\\Wintun"
#define WINTUN_SYMLINK_NAME  L"\\DosDevices\\Wintun"
#define WINTUN_RING_CAPACITY 65536U

typedef struct _WINTUN_DEVICE_EXT
{
    KSPIN_LOCK Lock;
    WINTUN_RING TxRing;
    WINTUN_RING RxRing;
    WINTUN_WG_SESSION Session;
    uint8_t TxBacking[WINTUN_RING_CAPACITY];
    uint8_t RxBacking[WINTUN_RING_CAPACITY];
    uint8_t ScratchPacket[WINTUN_DEFAULT_MTU + 64U];
} WINTUN_DEVICE_EXT, *PWINTUN_DEVICE_EXT;

static NTSTATUS NTAPI
WintunCreateClose(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
WintunDeviceControl(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp)
{
    PWINTUN_DEVICE_EXT Ext = (PWINTUN_DEVICE_EXT)DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    ULONG Code = Stack->Parameters.DeviceIoControl.IoControlCode;
    ULONG InLen = Stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG OutLen = Stack->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID Buf = Irp->AssociatedIrp.SystemBuffer;
    NTSTATUS Status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR Info = 0;
    KIRQL OldIrql;

    KeAcquireSpinLock(&Ext->Lock, &OldIrql);

    switch (Code)
    {
        case IOCTL_WINTUN_SET_SESSION:
            if (!Buf || InLen < sizeof(WINTUN_WG_SESSION_CONFIG))
            {
                Status = STATUS_INVALID_PARAMETER;
            }
            else if (WintunWgSessionInit(&Ext->Session, (const WINTUN_WG_SESSION_CONFIG *)Buf) == WINTUN_WG_OK)
            {
                Status = STATUS_SUCCESS;
            }
            else
            {
                Status = STATUS_INVALID_PARAMETER;
            }
            break;

        case IOCTL_WINTUN_TX_ENQUEUE:
            if (!Buf || InLen == 0)
            {
                Status = STATUS_INVALID_PARAMETER;
            }
            else
            {
                int Rc = WintunRingEnqueue(&Ext->TxRing, (const uint8_t *)Buf, InLen);
                Status = (Rc == WINTUN_OK) ? STATUS_SUCCESS :
                         (Rc == WINTUN_ERR_FULL) ? STATUS_DEVICE_BUSY : STATUS_INVALID_PARAMETER;
            }
            break;

        case IOCTL_WINTUN_TX_SEAL:
        {
            uint32_t IpLen = 0U;
            uint32_t FrameLen = 0U;
            int Rc;

            if (!Buf || OutLen < WINTUN_WG_HDR_SIZE + WINTUN_WG_TAG_SIZE)
            {
                Status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            Rc = WintunRingDequeue(&Ext->TxRing, Ext->ScratchPacket, sizeof(Ext->ScratchPacket), &IpLen);
            if (Rc == WINTUN_ERR_EMPTY)
            {
                Status = STATUS_NO_MORE_ENTRIES;
                break;
            }
            if (Rc != WINTUN_OK)
            {
                Status = STATUS_DATA_ERROR;
                break;
            }
            Rc = WintunWgSealTransport(&Ext->Session, Ext->ScratchPacket, IpLen,
                                       (uint8_t *)Buf, OutLen, &FrameLen);
            if (Rc == WINTUN_WG_OK)
            {
                Info = FrameLen;
                Status = STATUS_SUCCESS;
            }
            else if (Rc == WINTUN_WG_ERR_BUFFER_SMALL)
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            else
            {
                Status = STATUS_INVALID_DEVICE_STATE;
            }
            break;
        }

        case IOCTL_WINTUN_RX_OPEN:
        {
            uint32_t IpLen = 0U;
            int Rc;

            if (!Buf || InLen < WINTUN_WG_HDR_SIZE + WINTUN_WG_TAG_SIZE)
            {
                Status = STATUS_INVALID_PARAMETER;
                break;
            }
            Rc = WintunWgOpenTransport(&Ext->Session, (const uint8_t *)Buf, InLen,
                                       Ext->ScratchPacket, sizeof(Ext->ScratchPacket), &IpLen);
            if (Rc == WINTUN_WG_ERR_REPLAY)
            {
                Status = STATUS_DUPLICATE_OBJECTID;
            }
            else if (Rc == WINTUN_WG_ERR_AUTH_FAILED)
            {
                Status = STATUS_ACCESS_DENIED;
            }
            else if (Rc != WINTUN_WG_OK)
            {
                Status = STATUS_DATA_ERROR;
            }
            else if (IpLen == 0U)
            {
                Status = STATUS_SUCCESS;
            }
            else
            {
                int Enq = WintunRingEnqueue(&Ext->RxRing, Ext->ScratchPacket, IpLen);
                Status = (Enq == WINTUN_OK) ? STATUS_SUCCESS : STATUS_DEVICE_BUSY;
            }
            break;
        }

        case IOCTL_WINTUN_RX_DEQUEUE:
        {
            uint32_t IpLen = 0U;
            int Rc;

            if (!Buf || OutLen < 20U)
            {
                Status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            Rc = WintunRingDequeue(&Ext->RxRing, (uint8_t *)Buf, OutLen, &IpLen);
            if (Rc == WINTUN_OK)
            {
                Info = IpLen;
                Status = STATUS_SUCCESS;
            }
            else if (Rc == WINTUN_ERR_EMPTY)
            {
                Status = STATUS_NO_MORE_ENTRIES;
            }
            else if (Rc == WINTUN_ERR_BUFFER_TOO_SMALL)
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            else
            {
                Status = STATUS_DATA_ERROR;
            }
            break;
        }

        case IOCTL_WINTUN_GET_STATS:
            if (!Buf || OutLen < sizeof(WINTUN_DRV_STATS))
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            else
            {
                WINTUN_DRV_STATS *St = (WINTUN_DRV_STATS *)Buf;
                RtlZeroMemory(St, sizeof(*St));
                St->TxRing = Ext->TxRing.Stats;
                St->RxRing = Ext->RxRing.Stats;
                St->PacketsSealed = Ext->Session.PacketsSealed;
                St->PacketsOpened = Ext->Session.PacketsOpened;
                St->AuthFailures = Ext->Session.AuthFailures;
                St->ReplayDrops = Ext->Session.ReplayDrops;
                St->SessionActive = Ext->Session.Active;
                Info = sizeof(WINTUN_DRV_STATS);
                Status = STATUS_SUCCESS;
            }
            break;

        default:
            Status = STATUS_INVALID_DEVICE_REQUEST;
            break;
    }

    KeReleaseSpinLock(&Ext->Lock, OldIrql);

    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

static VOID NTAPI
WintunUnload(
    _In_ PDRIVER_OBJECT DriverObject)
{
    UNICODE_STRING SymLink;

    RtlInitUnicodeString(&SymLink, WINTUN_SYMLINK_NAME);
    IoDeleteSymbolicLink(&SymLink);
    if (DriverObject->DeviceObject)
        IoDeleteDevice(DriverObject->DeviceObject);
}

NTSTATUS NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING DevName, SymLink;
    PDEVICE_OBJECT DevObj = NULL;
    PWINTUN_DEVICE_EXT Ext;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(RegistryPath);

    RtlInitUnicodeString(&DevName, WINTUN_DEVICE_NAME);
    RtlInitUnicodeString(&SymLink, WINTUN_SYMLINK_NAME);

    Status = IoCreateDevice(DriverObject,
                            sizeof(WINTUN_DEVICE_EXT),
                            &DevName,
                            FILE_DEVICE_NETWORK,
                            FILE_DEVICE_SECURE_OPEN,
                            FALSE,
                            &DevObj);
    if (!NT_SUCCESS(Status))
        return Status;

    DevObj->Flags |= DO_BUFFERED_IO;
    Ext = (PWINTUN_DEVICE_EXT)DevObj->DeviceExtension;
    RtlZeroMemory(Ext, sizeof(*Ext));
    KeInitializeSpinLock(&Ext->Lock);
    WintunRingInit(&Ext->TxRing, Ext->TxBacking, WINTUN_RING_CAPACITY, WINTUN_DEFAULT_MTU);
    WintunRingInit(&Ext->RxRing, Ext->RxBacking, WINTUN_RING_CAPACITY, WINTUN_DEFAULT_MTU);

    Status = IoCreateSymbolicLink(&SymLink, &DevName);
    if (!NT_SUCCESS(Status))
    {
        IoDeleteDevice(DevObj);
        return Status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = WintunCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = WintunCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = WintunDeviceControl;
    DriverObject->DriverUnload = WintunUnload;
    return STATUS_SUCCESS;
}
