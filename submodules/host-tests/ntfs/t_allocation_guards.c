/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Validation and dismount guards in NTFS sparse, zero-data, and compression controls
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/filesystems/ntfs_new/ntfspch.h"
#include "drivers/filesystems/ntfs_new/include/fsctrl.h"
#include "drivers/filesystems/ntfs_new/allocation.c"
#include <hostrt.h>

static UCHAR DummyRecBuf[16];
static UCHAR DummyVolBuf[16];
static FileRecordHeader DummyHeader;
static BOOLEAN VolumeReadOnly;
static BOOLEAN StreamSparse;
static BOOLEAN StreamCompressed;
static ULONG DataChanges;
static ULONG Queries;
static BOOLEAN LastSparseValue;
static BOOLEAN LastCompressValue;
static ULONGLONG LastZeroStart;
static ULONGLONG LastZeroEnd;

BOOLEAN NtfsVolumeIsReadOnly(PNtfsVolume Volume)
{
    UNREFERENCED_PARAMETER(Volume);
    return VolumeReadOnly;
}

FileRecordHeader *NtfsFileRecordGetHeader(PNtfsFileRecord Record)
{
    UNREFERENCED_PARAMETER(Record);
    return &DummyHeader;
}

PAttribute NtfsFileRecordGetAttribute(NtfsFileRecord *FileRecord, AttributeType Type, PWSTR Name)
{
    UNREFERENCED_PARAMETER(FileRecord);
    UNREFERENCED_PARAMETER(Type);
    UNREFERENCED_PARAMETER(Name);
    return NULL;
}

NTSTATUS NtfsFileRecordGetBasicInformation(NtfsFileRecord *FileRecord, NtfsFileBasicInformation *Info)
{
    UNREFERENCED_PARAMETER(FileRecord);
    RtlZeroMemory(Info, sizeof(*Info));
    if (StreamSparse)
        Info->FileAttributes = FILE_ATTRIBUTE_SPARSE_FILE;
    return STATUS_SUCCESS;
}

NTSTATUS NtfsBeginDataChange(PNTFS_CONTROL Control, NTFS_CONTROL_CACHE Cache)
{
    UNREFERENCED_PARAMETER(Control);
    UNREFERENCED_PARAMETER(Cache);
    DataChanges++;
    return STATUS_SUCCESS;
}

VOID NtfsEndDataChange(PNTFS_CONTROL Control, BOOLEAN Changed)
{
    UNREFERENCED_PARAMETER(Control);
    UNREFERENCED_PARAMETER(Changed);
}

NTSTATUS NtfsBeginControl(PNTFS_CONTROL Control, NTFS_CONTROL_LOCK Lock)
{
    UNREFERENCED_PARAMETER(Control);
    UNREFERENCED_PARAMETER(Lock);
    Queries++;
    return STATUS_SUCCESS;
}

VOID NtfsEndControl(PNTFS_CONTROL Control, NTFS_CONTROL_LOCK Lock)
{
    UNREFERENCED_PARAMETER(Control);
    UNREFERENCED_PARAMETER(Lock);
}

NTSTATUS NtfsFileRecordSetSparse(NtfsFileRecord *FileRecord, AttributeType AttrType, PWSTR StreamName, BOOLEAN SetSparse)
{
    UNREFERENCED_PARAMETER(FileRecord);
    UNREFERENCED_PARAMETER(AttrType);
    UNREFERENCED_PARAMETER(StreamName);
    LastSparseValue = SetSparse;
    StreamSparse = SetSparse;
    return STATUS_SUCCESS;
}

NTSTATUS NtfsFileRecordSetZeroData(NtfsFileRecord *FileRecord, AttributeType AttrType, PWSTR StreamName, ULONGLONG FileOffset, ULONGLONG BeyondFinalZero)
{
    UNREFERENCED_PARAMETER(FileRecord);
    UNREFERENCED_PARAMETER(AttrType);
    UNREFERENCED_PARAMETER(StreamName);
    LastZeroStart = FileOffset;
    LastZeroEnd = BeyondFinalZero;
    return STATUS_SUCCESS;
}

NTSTATUS NtfsFileRecordGetCompression(NtfsFileRecord *FileRecord, PWSTR StreamName, PBOOLEAN Compressed)
{
    UNREFERENCED_PARAMETER(FileRecord);
    UNREFERENCED_PARAMETER(StreamName);
    *Compressed = StreamCompressed;
    return STATUS_SUCCESS;
}

NTSTATUS NtfsFileRecordSetCompression(NtfsFileRecord *FileRecord, PWSTR StreamName, BOOLEAN Compress)
{
    UNREFERENCED_PARAMETER(FileRecord);
    UNREFERENCED_PARAMETER(StreamName);
    LastCompressValue = Compress;
    StreamCompressed = Compress;
    return STATUS_SUCCESS;
}

static void ResetState(VolumeContextBlock *Vol, StreamContextBlock *Stream, FileContextBlock *File, NTFS_CONTROL *Ctrl)
{
    RtlZeroMemory(Vol, sizeof(*Vol));
    RtlZeroMemory(Stream, sizeof(*Stream));
    RtlZeroMemory(File, sizeof(*File));
    RtlZeroMemory(Ctrl, sizeof(*Ctrl));
    RtlZeroMemory(&DummyHeader, sizeof(DummyHeader));

    Vol->DiskVolume = (PNtfsVolume)(PVOID)DummyVolBuf;
    Stream->CommonFCBHeader.FileSize.QuadPart = 4096;
    File->StreamCB = Stream;
    File->FileRec = (PNtfsFileRecord)(PVOID)DummyRecBuf;
    File->RequestedType = TypeData;
    File->DesiredAccess = FILE_WRITE_DATA | FILE_READ_DATA;

    Ctrl->VolCB = Vol;
    Ctrl->FileCB = File;

    VolumeReadOnly = FALSE;
    StreamSparse = FALSE;
    StreamCompressed = FALSE;
    DataChanges = 0;
    Queries = 0;
    LastSparseValue = FALSE;
    LastCompressValue = FALSE;
    LastZeroStart = 0;
    LastZeroEnd = 0;
}

int main(void)
{
    VolumeContextBlock Vol;
    StreamContextBlock Stream;
    FileContextBlock File;
    NTFS_CONTROL Ctrl;
    BOOLEAN SparseFlag;
    FILE_ZERO_DATA_INFORMATION ZeroRange;
    USHORT CompFormat;

    /* 1. NtfsSetSparse: NULL Input with non-zero InputLength must return INVALID_PARAMETER */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    Ctrl.Input = NULL;
    Ctrl.InputLength = sizeof(BOOLEAN);
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(DataChanges == 0);

    /* 2. NtfsSetSparse: dismounted volume rejected before mutating */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    Vol.Dismounted = TRUE;
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(DataChanges == 0);

    /* 3. NtfsSetSparse: zero-length input defaults to Sparse = TRUE */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_SUCCESS);
    HOST_CHECK(LastSparseValue == TRUE && DataChanges == 1);
    HOST_CHECK(Ctrl.JournalReason == USN_REASON_BASIC_INFO_CHANGE);

    /* 4. NtfsSetSparse: explicit FALSE clears sparse flag */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    StreamSparse = TRUE;
    SparseFlag = FALSE;
    Ctrl.Input = &SparseFlag;
    Ctrl.InputLength = sizeof(SparseFlag);
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_SUCCESS);
    HOST_CHECK(LastSparseValue == FALSE && Ctrl.JournalReason == USN_REASON_BASIC_INFO_CHANGE);

    /* 5. NtfsSetSparse: read-only volume and insufficient access */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    VolumeReadOnly = TRUE;
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_MEDIA_WRITE_PROTECTED);
    ResetState(&Vol, &Stream, &File, &Ctrl);
    File.DesiredAccess = FILE_READ_DATA;
    HOST_CHECK(NtfsSetSparse(&Ctrl) == STATUS_ACCESS_DENIED);

    /* 6. NtfsSetZeroData: NULL Input with >= sizeof(range) must return INVALID_PARAMETER */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    Ctrl.Input = NULL;
    Ctrl.InputLength = sizeof(FILE_ZERO_DATA_INFORMATION);
    HOST_CHECK(NtfsSetZeroData(&Ctrl) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(DataChanges == 0);

    /* 7. NtfsSetZeroData: invalid bounds & dismounted volume */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    ZeroRange.FileOffset.QuadPart = -1;
    ZeroRange.BeyondFinalZero.QuadPart = 100;
    Ctrl.Input = &ZeroRange;
    Ctrl.InputLength = sizeof(ZeroRange);
    HOST_CHECK(NtfsSetZeroData(&Ctrl) == STATUS_INVALID_PARAMETER);
    ZeroRange.FileOffset.QuadPart = 200;
    ZeroRange.BeyondFinalZero.QuadPart = 100;
    HOST_CHECK(NtfsSetZeroData(&Ctrl) == STATUS_INVALID_PARAMETER);
    ZeroRange.FileOffset.QuadPart = 0;
    ZeroRange.BeyondFinalZero.QuadPart = 512;
    Vol.Dismounted = TRUE;
    HOST_CHECK(NtfsSetZeroData(&Ctrl) == STATUS_VOLUME_DISMOUNTED);

    /* 8. NtfsSetZeroData: valid zero range updates journal reason */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    ZeroRange.FileOffset.QuadPart = 128;
    ZeroRange.BeyondFinalZero.QuadPart = 1024;
    Ctrl.Input = &ZeroRange;
    Ctrl.InputLength = sizeof(ZeroRange);
    HOST_CHECK(NtfsSetZeroData(&Ctrl) == STATUS_SUCCESS);
    HOST_CHECK(LastZeroStart == 128 && LastZeroEnd == 1024 && Ctrl.JournalReason == USN_REASON_DATA_OVERWRITE);

    /* 9. NtfsGetCompression: dismounted volume and output guards */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    CompFormat = 0xFFFF;
    Ctrl.Output = &CompFormat;
    Ctrl.OutputLength = sizeof(CompFormat);
    Vol.Dismounted = TRUE;
    HOST_CHECK(NtfsGetCompression(&Ctrl) == STATUS_VOLUME_DISMOUNTED);
    HOST_CHECK(Queries == 0);

    ResetState(&Vol, &Stream, &File, &Ctrl);
    Ctrl.Output = NULL;
    Ctrl.OutputLength = sizeof(CompFormat);
    HOST_CHECK(NtfsGetCompression(&Ctrl) == STATUS_INVALID_USER_BUFFER);

    ResetState(&Vol, &Stream, &File, &Ctrl);
    StreamCompressed = TRUE;
    Ctrl.Output = &CompFormat;
    Ctrl.OutputLength = sizeof(CompFormat);
    HOST_CHECK(NtfsGetCompression(&Ctrl) == STATUS_SUCCESS);
    HOST_CHECK(CompFormat == COMPRESSION_FORMAT_LZNT1 && Ctrl.Information == sizeof(USHORT));

    /* 10. NtfsSetCompression: NULL Input with >= sizeof(USHORT), bad format, valid LZNT1 */
    ResetState(&Vol, &Stream, &File, &Ctrl);
    Ctrl.Input = NULL;
    Ctrl.InputLength = sizeof(USHORT);
    HOST_CHECK(NtfsSetCompression(&Ctrl) == STATUS_INVALID_PARAMETER);
    HOST_CHECK(DataChanges == 0);

    ResetState(&Vol, &Stream, &File, &Ctrl);
    CompFormat = 0x00FF;
    Ctrl.Input = &CompFormat;
    Ctrl.InputLength = sizeof(CompFormat);
    HOST_CHECK(NtfsSetCompression(&Ctrl) == STATUS_INVALID_PARAMETER);

    CompFormat = COMPRESSION_FORMAT_LZNT1;
    HOST_CHECK(NtfsSetCompression(&Ctrl) == STATUS_SUCCESS);
    HOST_CHECK(LastCompressValue == TRUE && Ctrl.JournalReason == USN_REASON_COMPRESSION_CHANGE);

    return HOST_CHECK_DONE();
}
