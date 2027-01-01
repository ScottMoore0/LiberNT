/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Btrfs FSCTL dismount guards and reparse-point symlink overflow checks
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/filesystems/btrfs/btrfsp.h"
#include "drivers/filesystems/btrfs/fsctl.c"
#include <hostrt.h>

static BTRFS_VCB TestVcb;
static BTRFS_FCB TestFcb;
static ULONG MockTargetLength;
static const char MockTarget[] = "/usr/bin/target";
static ULONG SymlinkReads;

BOOLEAN BtrfsIsFsDevice(PDEVICE_OBJECT DeviceObject)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return FALSE;
}

PBTRFS_VCB BtrfsDeviceVcb(PDEVICE_OBJECT DeviceObject)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return &TestVcb;
}

NTSTATUS BtrfsFlushVolume(PBTRFS_VCB Vcb)
{
    UNREFERENCED_PARAMETER(Vcb);
    return STATUS_SUCCESS;
}

VOID BtrfsDereferenceVcb(PBTRFS_VCB Vcb)
{
    UNREFERENCED_PARAMETER(Vcb);
}

NTSTATUS BtrfsMountVolume(PDEVICE_OBJECT TargetDevice, PVPB Vpb)
{
    UNREFERENCED_PARAMETER(TargetDevice);
    UNREFERENCED_PARAMETER(Vpb);
    return STATUS_UNRECOGNIZED_VOLUME;
}

NTSTATUS BtrfsVerifyVolume(PIRP Irp)
{
    UNREFERENCED_PARAMETER(Irp);
    return STATUS_SUCCESS;
}

NTSTATUS BtrfsCompleteRequest(PIRP Irp, NTSTATUS Status, ULONG_PTR Information)
{
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    return Status;
}

NTSTATUS BtrfsReadSymlink(PBTRFS_FCB Fcb, PCHAR *TargetOut, PULONG LengthOut)
{
    PCHAR Buf;

    UNREFERENCED_PARAMETER(Fcb);
    SymlinkReads++;
    Buf = ExAllocatePoolWithTag(PagedPool, sizeof(MockTarget), TAG_BTRFS);
    if (Buf == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlCopyMemory(Buf, MockTarget, sizeof(MockTarget));
    *TargetOut = Buf;
    *LengthOut = MockTargetLength;
    return STATUS_SUCCESS;
}

static NTSTATUS SendFsctl(ULONG Code, PVOID OutBuf, ULONG OutLen, PULONG_PTR InfoOut)
{
    static DEVICE_OBJECT DevObj;
    static FILE_OBJECT FileObj;
    PIRP Irp = HostAllocateIrp(1);
    PIO_STACK_LOCATION Stack;
    NTSTATUS Status;

    RtlZeroMemory(&DevObj, sizeof(DevObj));
    RtlZeroMemory(&FileObj, sizeof(FileObj));
    FileObj.FsContext = &TestFcb;

    Stack = IoGetCurrentIrpStackLocation(Irp);
    Stack->MajorFunction = IRP_MJ_FILE_SYSTEM_CONTROL;
    Stack->MinorFunction = IRP_MN_USER_FS_REQUEST;
    Stack->FileObject = &FileObj;
    Stack->Parameters.FileSystemControl.FsControlCode = Code;
    Stack->Parameters.FileSystemControl.OutputBufferLength = OutLen;
    Irp->AssociatedIrp.SystemBuffer = OutBuf;

    Status = BtrfsUserFsRequest(&DevObj, Irp, InfoOut);
    IoFreeIrp(Irp);
    return Status;
}

int main(void)
{
    static VPB Vpb;
    UCHAR OutBuf[128];
    ULONG_PTR Info = 0;
    PBTRFS_LX_REPARSE_BUFFER Reparse = (PBTRFS_LX_REPARSE_BUFFER)OutBuf;

    RtlZeroMemory(&TestVcb, sizeof(TestVcb));
    RtlZeroMemory(&TestFcb, sizeof(TestFcb));
    RtlZeroMemory(&Vpb, sizeof(Vpb));
    ExInitializeResourceLite(&TestVcb.Resource);
    ExInitializeResourceLite(&TestFcb.MainResource);
    TestVcb.Writable = TRUE;
    TestVcb.Vpb = &Vpb;
    TestFcb.Vcb = &TestVcb;
    TestFcb.Volume = TRUE;
    TestFcb.ReparseTag = IO_REPARSE_TAG_LX_SYMLINK;

    /* 1. Oversized symlink TargetLength (> MAXUSHORT - 4) must fail cleanly without overflow */
    MockTargetLength = 0xFFFFFFFCU; /* Would wrap Header + 4 + TargetLength in 32-bit math */
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, sizeof(OutBuf), &Info) == STATUS_IO_REPARSE_DATA_INVALID);
    HOST_CHECK(Info == 0);

    MockTargetLength = MAXUSHORT; /* Would truncate ReparseDataLength (USHORT) */
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, sizeof(OutBuf), &Info) == STATUS_IO_REPARSE_DATA_INVALID);
    HOST_CHECK(Info == 0);

    /* 2. Normal symlink read + buffer overflow boundary check */
    MockTargetLength = (ULONG)(sizeof(MockTarget) - 1);
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, REPARSE_DATA_BUFFER_HEADER_SIZE + sizeof(ULONG) + MockTargetLength - 1, &Info) == STATUS_BUFFER_OVERFLOW);
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, sizeof(OutBuf), &Info) == STATUS_SUCCESS);
    HOST_CHECK(Reparse->ReparseTag == IO_REPARSE_TAG_LX_SYMLINK);
    HOST_CHECK(Reparse->ReparseDataLength == (USHORT)(sizeof(ULONG) + MockTargetLength));
    HOST_CHECK(Info == REPARSE_DATA_BUFFER_HEADER_SIZE + sizeof(ULONG) + MockTargetLength);
    HOST_CHECK(RtlCompareMemory(Reparse->Target, MockTarget, MockTargetLength) == MockTargetLength);

    /* 3. Pool allocation failure during symlink read propagates cleanly */
    HostPoolFailAfter = 0;
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, sizeof(OutBuf), &Info) == STATUS_INSUFFICIENT_RESOURCES);
    HostPoolFailAfter = -1;

    /* 4. Dismounted volume rejected across reparse, dirty, sparse, lock FSCTLs */
    TestVcb.Dismounted = TRUE;
    SymlinkReads = 0;
    HOST_CHECK(SendFsctl(FSCTL_GET_REPARSE_POINT, OutBuf, sizeof(OutBuf), &Info) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(SymlinkReads == 0);
    HOST_CHECK(SendFsctl(FSCTL_MARK_VOLUME_DIRTY, NULL, 0, &Info) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(SendFsctl(FSCTL_SET_SPARSE, NULL, 0, &Info) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(SendFsctl(FSCTL_LOCK_VOLUME, NULL, 0, &Info) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(SendFsctl(FSCTL_IS_VOLUME_MOUNTED, NULL, 0, &Info) == STATUS_VOLUME_DISMOUNTED);

    /* 5. Mounted volume lock succeeds when OpenHandles <= 1 */
    TestVcb.Dismounted = FALSE;
    TestVcb.OpenHandles = 1;
    HOST_CHECK(SendFsctl(FSCTL_LOCK_VOLUME, NULL, 0, &Info) == STATUS_SUCCESS);
    HOST_CHECK(TestVcb.Locked == TRUE);

    return HOST_CHECK_DONE();
}
