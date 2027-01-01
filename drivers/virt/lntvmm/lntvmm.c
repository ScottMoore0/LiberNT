/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NT kernel device driver exposing \\.\LntVmm for WinHvPlatform.dll
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <ntddk.h>
#include <libernt/drivers/lntvmm.h>

#define LNTVMM_DEVICE_NAME  L"\\Device\\LntVmm"
#define LNTVMM_SYMLINK_NAME L"\\DosDevices\\LntVmm"

static FAST_MUTEX LntVmmLock;
static LNTVMM_PARTITION LntVmmPartitions[LNTVMM_MAX_PARTITIONS];
static ULONG LntVmmNextPartId = 1;

static LNTVMM_PARTITION *FindPartitionLocked(uint32_t PartitionId)
{
    ULONG i;
    for (i = 0; i < LNTVMM_MAX_PARTITIONS; ++i)
    {
        if (LntVmmPartitions[i].Active && LntVmmPartitions[i].PartitionId == PartitionId)
            return &LntVmmPartitions[i];
    }
    return NULL;
}

static NTSTATUS NTAPI LntVmmCreateClose(PDEVICE_OBJECT DevObj, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DevObj);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI LntVmmDeviceControl(PDEVICE_OBJECT DevObj, PIRP Irp)
{
    PIO_STACK_LOCATION Sp = IoGetCurrentIrpStackLocation(Irp);
    ULONG Code = Sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG InLen = Sp->Parameters.DeviceIoControl.InputBufferLength;
    ULONG OutLen = Sp->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID Buf = Irp->AssociatedIrp.SystemBuffer;
    NTSTATUS Status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR Info = 0;

    UNREFERENCED_PARAMETER(DevObj);

    switch (Code)
    {
        case IOCTL_LNTVMM_GET_CAPABILITY:
            if (OutLen < sizeof(LNTVMM_CAPABILITY))
                Status = STATUS_BUFFER_TOO_SMALL;
            else
            {
                LntVmmArchQueryCapability((LNTVMM_CAPABILITY *)Buf);
                Status = STATUS_SUCCESS;
                Info = sizeof(LNTVMM_CAPABILITY);
            }
            break;

        case IOCTL_LNTVMM_CREATE_PARTITION:
            if (OutLen < sizeof(LNTVMM_PARTITION_REQ))
                Status = STATUS_BUFFER_TOO_SMALL;
            else
            {
                ULONG i;
                ExAcquireFastMutex(&LntVmmLock);
                Status = STATUS_INSUFFICIENT_RESOURCES;
                for (i = 0; i < LNTVMM_MAX_PARTITIONS; ++i)
                {
                    if (!LntVmmPartitions[i].Active)
                    {
                        uint32_t Id = LntVmmNextPartId++;
                        LntVmmPartitionInit(&LntVmmPartitions[i], Id);
                        ((LNTVMM_PARTITION_REQ *)Buf)->PartitionId = Id;
                        ((LNTVMM_PARTITION_REQ *)Buf)->ProcessorCount = 1;
                        Status = STATUS_SUCCESS;
                        Info = sizeof(LNTVMM_PARTITION_REQ);
                        break;
                    }
                }
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_DELETE_PARTITION:
            if (InLen < sizeof(LNTVMM_PARTITION_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(((LNTVMM_PARTITION_REQ *)Buf)->PartitionId);
                if (Part)
                {
                    RtlZeroMemory(Part, sizeof(*Part));
                    Status = STATUS_SUCCESS;
                }
                else
                    Status = STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_SETUP_PARTITION:
            if (InLen < sizeof(LNTVMM_PARTITION_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_PARTITION_REQ *Req = (LNTVMM_PARTITION_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (!Part)
                    Status = STATUS_NOT_FOUND;
                else if (Req->ProcessorCount == 0 || Req->ProcessorCount > LNTVMM_MAX_VCPUS)
                    Status = STATUS_INVALID_PARAMETER;
                else
                {
                    Part->ProcessorCount = Req->ProcessorCount;
                    Part->SetupDone = 1;
                    Status = STATUS_SUCCESS;
                }
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_MAP_GPA_RANGE:
            if (InLen < sizeof(LNTVMM_GPA_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_GPA_REQ *Req = (LNTVMM_GPA_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (!Part)
                    Status = STATUS_NOT_FOUND;
                else
                    Status = LntVmmMapGpaRange(Part, Req->GuestPhysicalAddress, Req->HostVirtualAddress,
                                               Req->SizeInBytes, Req->Flags) ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_UNMAP_GPA_RANGE:
            if (InLen < sizeof(LNTVMM_GPA_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_GPA_REQ *Req = (LNTVMM_GPA_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (!Part)
                    Status = STATUS_NOT_FOUND;
                else
                    Status = LntVmmUnmapGpaRange(Part, Req->GuestPhysicalAddress, Req->SizeInBytes)
                             ? STATUS_SUCCESS : STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_CREATE_VCPU:
            if (InLen < sizeof(LNTVMM_VCPU_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_VCPU_REQ *Req = (LNTVMM_VCPU_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                Status = (Part && LntVmmCreateVcpu(Part, Req->VpIndex)) ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_DELETE_VCPU:
            if (InLen < sizeof(LNTVMM_VCPU_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_VCPU_REQ *Req = (LNTVMM_VCPU_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                Status = (Part && LntVmmDeleteVcpu(Part, Req->VpIndex)) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_GET_REGISTERS:
            if (InLen < sizeof(LNTVMM_REGS_REQ) || OutLen < sizeof(LNTVMM_REGS_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_REGS_REQ *Req = (LNTVMM_REGS_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (Part && Req->VpIndex < LNTVMM_MAX_VCPUS && Part->Vcpus[Req->VpIndex].Active)
                {
                    Req->Regs = Part->Vcpus[Req->VpIndex].Regs;
                    Status = STATUS_SUCCESS;
                    Info = sizeof(LNTVMM_REGS_REQ);
                }
                else
                    Status = STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_SET_REGISTERS:
            if (InLen < sizeof(LNTVMM_REGS_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_REGS_REQ *Req = (LNTVMM_REGS_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (Part && Req->VpIndex < LNTVMM_MAX_VCPUS && Part->Vcpus[Req->VpIndex].Active)
                {
                    Part->Vcpus[Req->VpIndex].Regs = Req->Regs;
                    Status = STATUS_SUCCESS;
                }
                else
                    Status = STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_RUN_VCPU:
            if (InLen < sizeof(LNTVMM_RUN_REQ) || OutLen < sizeof(LNTVMM_RUN_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_RUN_REQ *Req = (LNTVMM_RUN_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (Part && Req->VpIndex < LNTVMM_MAX_VCPUS && Part->Vcpus[Req->VpIndex].Active)
                {
                    LntVmmArchRunVcpu(Part, &Part->Vcpus[Req->VpIndex], &Req->Exit);
                    Status = STATUS_SUCCESS;
                    Info = sizeof(LNTVMM_RUN_REQ);
                }
                else
                    Status = STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        case IOCTL_LNTVMM_REQUEST_INTERRUPT:
            if (InLen < sizeof(LNTVMM_INTR_REQ))
                Status = STATUS_INVALID_PARAMETER;
            else
            {
                LNTVMM_INTR_REQ *Req = (LNTVMM_INTR_REQ *)Buf;
                LNTVMM_PARTITION *Part;
                ExAcquireFastMutex(&LntVmmLock);
                Part = FindPartitionLocked(Req->PartitionId);
                if (Part && Req->VpIndex < LNTVMM_MAX_VCPUS && Part->Vcpus[Req->VpIndex].Active)
                    Status = LntVmmApicQueueInterrupt(&Part->Vcpus[Req->VpIndex].Apic, Req->Vector)
                             ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
                else
                    Status = STATUS_NOT_FOUND;
                ExReleaseFastMutex(&LntVmmLock);
            }
            break;

        default:
            break;
    }

    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

static VOID NTAPI LntVmmUnload(PDRIVER_OBJECT DriverObject)
{
    UNICODE_STRING SymLink = RTL_CONSTANT_STRING(LNTVMM_SYMLINK_NAME);
    IoDeleteSymbolicLink(&SymLink);
    if (DriverObject->DeviceObject)
        IoDeleteDevice(DriverObject->DeviceObject);
}

NTSTATUS NTAPI DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING DevName = RTL_CONSTANT_STRING(LNTVMM_DEVICE_NAME);
    UNICODE_STRING SymLink = RTL_CONSTANT_STRING(LNTVMM_SYMLINK_NAME);
    PDEVICE_OBJECT DevObj = NULL;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(RegistryPath);
    ExInitializeFastMutex(&LntVmmLock);
    RtlZeroMemory(LntVmmPartitions, sizeof(LntVmmPartitions));

    Status = IoCreateDevice(DriverObject, 0, &DevName, FILE_DEVICE_UNKNOWN,
                            FILE_DEVICE_SECURE_OPEN, FALSE, &DevObj);
    if (!NT_SUCCESS(Status))
        return Status;

    Status = IoCreateSymbolicLink(&SymLink, &DevName);
    if (!NT_SUCCESS(Status))
    {
        IoDeleteDevice(DevObj);
        return Status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = LntVmmCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = LntVmmCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = LntVmmDeviceControl;
    DriverObject->DriverUnload = LntVmmUnload;
    DevObj->Flags |= DO_BUFFERED_IO;
    DevObj->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
