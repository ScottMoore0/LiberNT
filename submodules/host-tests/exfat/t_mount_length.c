/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ExFatMountVolume rejects zero/negative disk length with STATUS_UNRECOGNIZED_VOLUME
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/filesystems/exfat/exfat.h"
#include "drivers/filesystems/exfat/fsctl.c"
#include <hostrt.h>

static DEVICE_OBJECT FsDevice;
static DEVICE_OBJECT StorageDev;
static EXFAT_GLOBAL_DATA Global;
PEXFAT_GLOBAL_DATA ExFatGlobalData = &Global;

static ULONG MockBytesPerSector = 512;
static BYTE MockSectorShift = 9;
static LONGLONG MockDiskLength = 0;
static NTSTATUS MockLengthStatus = STATUS_SUCCESS;
static ULONG DevicesCreated;

NTSTATUS ExFatDeviceIoControl(PDEVICE_OBJECT DeviceObject, ULONG IoControlCode, PVOID InputBuffer, ULONG InputLength,
                              PVOID OutputBuffer, PULONG OutputLength)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(InputBuffer);
    UNREFERENCED_PARAMETER(InputLength);

    if (IoControlCode == IOCTL_DISK_GET_DRIVE_GEOMETRY)
    {
        PDISK_GEOMETRY Geo = (PDISK_GEOMETRY)OutputBuffer;
        RtlZeroMemory(Geo, sizeof(*Geo));
        Geo->BytesPerSector = MockBytesPerSector;
        *OutputLength = sizeof(*Geo);
        return STATUS_SUCCESS;
    }
    if (IoControlCode == IOCTL_DISK_GET_LENGTH_INFO)
    {
        PGET_LENGTH_INFORMATION Len = (PGET_LENGTH_INFORMATION)OutputBuffer;
        RtlZeroMemory(Len, sizeof(*Len));
        Len->Length.QuadPart = MockDiskLength;
        *OutputLength = sizeof(*Len);
        return MockLengthStatus;
    }
    return STATUS_INVALID_DEVICE_REQUEST;
}

NTSTATUS ExFatReadWriteDevice(PDEVICE_OBJECT DeviceObject, UCHAR MajorFunction, PVOID Buffer, ULONG Length,
                              PLARGE_INTEGER Offset, BOOLEAN OverrideVerify)
{
    PUCHAR BootSector = (PUCHAR)Buffer;

    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(MajorFunction);
    UNREFERENCED_PARAMETER(Offset);
    UNREFERENCED_PARAMETER(OverrideVerify);
    RtlZeroMemory(BootSector, Length);
    RtlCopyMemory(&BootSector[EXFAT_NAME_OFFSET], "EXFAT   ", EXFAT_NAME_LENGTH);
    BootSector[EXFAT_SECTOR_SHIFT_OFFSET] = MockSectorShift;
    BootSector[EXFAT_BOOT_SIGNATURE_OFFSET] = 0x55;
    BootSector[EXFAT_BOOT_SIGNATURE_OFFSET + 1] = 0xAA;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI IoCreateDevice(PDRIVER_OBJECT DriverObject, ULONG DeviceExtensionSize, PUNICODE_STRING DeviceName,
                              DEVICE_TYPE DeviceType, ULONG DeviceCharacteristics, BOOLEAN Exclusive,
                              PDEVICE_OBJECT *DeviceObject)
{
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(DeviceExtensionSize);
    UNREFERENCED_PARAMETER(DeviceName);
    UNREFERENCED_PARAMETER(DeviceType);
    UNREFERENCED_PARAMETER(DeviceCharacteristics);
    UNREFERENCED_PARAMETER(Exclusive);
    UNREFERENCED_PARAMETER(DeviceObject);
    DevicesCreated++;
    return STATUS_INSUFFICIENT_RESOURCES;
}

static NTSTATUS RunMount(void)
{
    static VPB Vpb;
    PIRP Irp = HostAllocateIrp(1);
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS Status;

    RtlZeroMemory(&Vpb, sizeof(Vpb));
    Stack->MajorFunction = IRP_MJ_FILE_SYSTEM_CONTROL;
    Stack->MinorFunction = IRP_MN_MOUNT_VOLUME;
    Stack->Parameters.MountVolume.DeviceObject = &StorageDev;
    Stack->Parameters.MountVolume.Vpb = &Vpb;

    Status = ExFatMountVolume(&FsDevice, Irp);
    IoFreeIrp(Irp);
    return Status;
}

int main(void)
{
    RtlZeroMemory(&Global, sizeof(Global));
    Global.DeviceObject = &FsDevice;
    DevicesCreated = 0;

    /* 1. Zero-length disk with STATUS_SUCCESS from IOCTL must fail with STATUS_UNRECOGNIZED_VOLUME */
    MockBytesPerSector = 512;
    MockSectorShift = 9;
    MockLengthStatus = STATUS_SUCCESS;
    MockDiskLength = 0;
    HOST_CHECK(RunMount() == STATUS_UNRECOGNIZED_VOLUME);
    HOST_CHECK(DevicesCreated == 0);

    /* 2. Negative disk length must also fail with STATUS_UNRECOGNIZED_VOLUME */
    MockDiskLength = -512;
    HOST_CHECK(RunMount() == STATUS_UNRECOGNIZED_VOLUME);
    HOST_CHECK(DevicesCreated == 0);

    /* 3. Underlying IOCTL error status is preserved */
    MockLengthStatus = STATUS_DEVICE_NOT_READY;
    MockDiskLength = 1048576;
    HOST_CHECK(RunMount() == STATUS_DEVICE_NOT_READY);
    HOST_CHECK(DevicesCreated == 0);

    /* 4. Invalid sector shift rejected before length check */
    MockLengthStatus = STATUS_SUCCESS;
    MockSectorShift = 4;
    HOST_CHECK(RunMount() == STATUS_UNRECOGNIZED_VOLUME);
    MockSectorShift = 9;

    /* 5. Pool allocation failure for boot sector returns STATUS_INSUFFICIENT_RESOURCES */
    HostPoolFailAfter = 0;
    HOST_CHECK(RunMount() == STATUS_INSUFFICIENT_RESOURCES);
    HostPoolFailAfter = -1;

    /* 6. Valid positive length proceeds to IoCreateDevice (no spurious early failure) */
    MockDiskLength = 1048576;
    HOST_CHECK(RunMount() == STATUS_INSUFFICIENT_RESOURCES);
    HOST_CHECK(DevicesCreated == 1);

    return HOST_CHECK_DONE();
}
