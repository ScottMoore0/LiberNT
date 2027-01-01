/*
 * PROJECT:     LiberNT NT Virtual Memory Subsystem
 * FILE:        ntoskrnl/nvs/nt/ntci.c
 * PURPOSE:     Process image signing policy at image section creation
 *
 * SPDX-FileCopyrightText: 2026 Ahmed ARIF
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include <mm/nt/mint.h>
#include <libernt/ci.h>
#include "catalog.h"

#include <debug.h>

#define TAG_CODE_INTEGRITY 'gImM'
#define MI_CI_CHUNK (64 * 1024)
#define MI_CI_LISTING (16 * 1024)
#define MI_CI_MAX_CATALOG (64 * 1024 * 1024)

typedef struct _MI_CI_FILE
{
    PFILE_OBJECT File;
    PUCHAR Bounce;
    NTSTATUS Status;
} MI_CI_FILE, *PMI_CI_FILE;

void *
CiAllocate(size_t Count, size_t Size)
{
    PVOID Buffer;

    if (!Count || !Size || Count > (SIZE_T)-1 / Size)
        return NULL;

    Buffer = ExAllocatePoolWithTag(PagedPool, Count * Size, TAG_CODE_INTEGRITY);
    if (Buffer)
        RtlZeroMemory(Buffer, Count * Size);

    return Buffer;
}

void
CiFree(void *Allocation)
{
    if (Allocation)
        ExFreePoolWithTag(Allocation, TAG_CODE_INTEGRITY);
}

static int
MiCiReadFile(void *Context, uint64_t Offset, void *Buffer, size_t Length)
{
    PMI_CI_FILE File = Context;
    PUCHAR Output = Buffer;

    if (Length > MAXULONG - 2 * PAGE_SIZE || Offset > MAXLONGLONG - Length)
    {
        File->Status = STATUS_INVALID_PARAMETER;
        return 0;
    }

    while (Length != 0)
    {
        ULONG Adjustment = (ULONG)(Offset & (PAGE_SIZE - 1));
        ULONG Chunk = (ULONG)min(Length, (size_t)(MI_CI_CHUNK - Adjustment));
        ULONG Transferred;

        File->Status = MiPagingIo(File->File, Offset - Adjustment, ROUND_TO_PAGES(Chunk + Adjustment), File->Bounce,
                                  FALSE, &Transferred);
        if (!NT_SUCCESS(File->Status))
            return 0;

        if (Transferred < Chunk + Adjustment)
        {
            File->Status = STATUS_END_OF_FILE;
            return 0;
        }

        RtlCopyMemory(Output, File->Bounce + Adjustment, Chunk);
        Output += Chunk;
        Offset += Chunk;
        Length -= Chunk;
    }

    return 1;
}

static
BOOLEAN
MiCatalogListsImage(
    _In_ HANDLE Directory,
    _In_ PFILE_DIRECTORY_INFORMATION Entry,
    _In_reads_(32) const UCHAR *Sha256,
    _In_reads_(20) const UCHAR *Sha1,
    _In_ ULONGLONG Now)
{
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK IoStatus;
    UNICODE_STRING Name;
    LARGE_INTEGER Offset;
    BOOLEAN Listed = FALSE;
    PUCHAR Catalog;
    HANDLE Handle;
    NTSTATUS Status;
    ULONG Size;

    PAGED_CODE();
    ASSERT(Entry->EndOfFile.QuadPart > 0);
    ASSERT(Entry->EndOfFile.QuadPart <= MI_CI_MAX_CATALOG);
    ASSERT(Entry->FileNameLength <= MAXUSHORT);
    ASSERT((Entry->FileNameLength & 1) == 0);

    Size = (ULONG)Entry->EndOfFile.QuadPart;
    Name.Buffer = Entry->FileName;
    Name.Length = Name.MaximumLength = (USHORT)Entry->FileNameLength;
    InitializeObjectAttributes(&Attributes, &Name, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, Directory, NULL);
    Status = ZwOpenFile(&Handle, FILE_READ_DATA | SYNCHRONIZE, &Attributes, &IoStatus, FILE_SHARE_READ,
                        FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT);
    if (!NT_SUCCESS(Status))
        return FALSE;

    Catalog = ExAllocatePoolWithTag(PagedPool, Size, TAG_CODE_INTEGRITY);
    if (Catalog)
    {
        Offset.QuadPart = 0;
        Status = ZwReadFile(Handle, NULL, NULL, NULL, &IoStatus, Catalog, Size, &Offset, NULL);
        if (NT_SUCCESS(Status) && IoStatus.Information == Size)
            Listed = CiCatalogListsImage(Catalog, Size, Sha256, Sha1, Now) != 0;
        ExFreePoolWithTag(Catalog, TAG_CODE_INTEGRITY);
    }

    ZwClose(Handle);
    return Listed;
}

static
BOOLEAN
MiImageInDriverCatalogs(
    _In_ PMI_CI_FILE File,
    _In_ ULONGLONG Size,
    _In_ ULONGLONG Now)
{
    UNICODE_STRING Path = RTL_CONSTANT_STRING(L"\\SystemRoot\\System32\\CatRoot\\{F750E6C3-38EE-11D1-85E5-00C04FC295EE}");
    UNICODE_STRING Pattern = RTL_CONSTANT_STRING(L"*.cat");
    PFILE_DIRECTORY_INFORMATION Entry;
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK IoStatus;
    UCHAR Sha256[64], Sha1[64];
    BOOLEAN Listed = FALSE, First = TRUE;
    PUCHAR Listing;
    HANDLE Directory;
    NTSTATUS Status;

    PAGED_CODE();

    if (!CiImageDigest(MiCiReadFile, File, Size, 0, Sha256) || !CiImageDigest(MiCiReadFile, File, Size, 1, Sha1))
        return FALSE;

    InitializeObjectAttributes(&Attributes, &Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = ZwOpenFile(&Directory, FILE_LIST_DIRECTORY | SYNCHRONIZE, &Attributes, &IoStatus,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT);
    if (!NT_SUCCESS(Status))
        return FALSE;

    /* TODO: look the digest up in an index of the installed catalogs instead of reading each one */
    Listing = ExAllocatePoolWithTag(PagedPool, MI_CI_LISTING, TAG_CODE_INTEGRITY);
    while (Listing && !Listed)
    {
        Status = ZwQueryDirectoryFile(Directory, NULL, NULL, NULL, &IoStatus, Listing, MI_CI_LISTING,
                                      FileDirectoryInformation, FALSE, First ? &Pattern : NULL, First);
        First = FALSE;
        if (!NT_SUCCESS(Status))
            break;

        Entry = (PFILE_DIRECTORY_INFORMATION)Listing;
        for (;;)
        {
            if (!(Entry->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) && Entry->EndOfFile.QuadPart > 0 &&
                Entry->EndOfFile.QuadPart <= MI_CI_MAX_CATALOG && Entry->FileNameLength <= MAXUSHORT &&
                !(Entry->FileNameLength & 1))
            {
                Listed = MiCatalogListsImage(Directory, Entry, Sha256, Sha1, Now);
            }
            if (Listed || !Entry->NextEntryOffset)
                break;
            Entry = (PFILE_DIRECTORY_INFORMATION)((PUCHAR)Entry + Entry->NextEntryOffset);
        }
    }

    if (Listing)
        ExFreePoolWithTag(Listing, TAG_CODE_INTEGRITY);
    ZwClose(Directory);
    return Listed;
}

#define MI_CI_MAX_OWNER_ROOTS 16
#define MI_CI_MAX_OWNER_CERT  16384

static
BOOLEAN
MiVerifyOwnerTrustedImage(
    _Inout_ PMI_CI_FILE File,
    _In_ ULONGLONG FileSize,
    _In_ ULONGLONG Now)
{
    static const UNICODE_STRING KeyName = RTL_CONSTANT_STRING(
        L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Control\\CI\\TrustedRoots");
    OBJECT_ATTRIBUTES Attributes;
    HANDLE KeyHandle = NULL;
    PKEY_VALUE_FULL_INFORMATION Info = NULL;
    ULONG InfoSize = sizeof(KEY_VALUE_FULL_INFORMATION) + 256 + MI_CI_MAX_OWNER_CERT;
    CI_TRUST_ROOT Roots[MI_CI_MAX_OWNER_ROOTS];
    PUCHAR RootBuffers[MI_CI_MAX_OWNER_ROOTS];
    SIZE_T RootCount = 0, i;
    UCHAR ImageSha256[32];
    BOOLEAN HaveSha256 = FALSE;
    BOOLEAN Verified = FALSE;
    ULONG Index = 0, ResultLength;
    NTSTATUS Status;

    PAGED_CODE();

    InitializeObjectAttributes(&Attributes, (PUNICODE_STRING)&KeyName,
                               OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = ZwOpenKey(&KeyHandle, KEY_READ, &Attributes);
    if (!NT_SUCCESS(Status))
        return FALSE;

    Info = ExAllocatePoolWithTag(PagedPool, InfoSize, TAG_CODE_INTEGRITY);
    if (!Info)
    {
        ZwClose(KeyHandle);
        return FALSE;
    }

    for (;; ++Index)
    {
        Status = ZwEnumerateValueKey(KeyHandle, Index, KeyValueFullInformation,
                                     Info, InfoSize, &ResultLength);
        if (Status == STATUS_NO_MORE_ENTRIES)
            break;
        if (!NT_SUCCESS(Status) || Info->Type != REG_BINARY || Info->DataLength == 0)
            continue;

        if (Info->DataLength == 32)
        {
            const UCHAR (*Entry)[32] = (const UCHAR (*)[32])((PUCHAR)Info + Info->DataOffset);
            if (!HaveSha256)
                HaveSha256 = CiImageDigest(MiCiReadFile, File, FileSize, 0, ImageSha256) != 0;
            if (HaveSha256 && CiDigestInAllowlist(ImageSha256, Entry, 1))
            {
                Verified = TRUE;
                break;
            }
        }
        else if (RootCount < MI_CI_MAX_OWNER_ROOTS && Info->DataLength <= MI_CI_MAX_OWNER_CERT)
        {
            PUCHAR Copy = ExAllocatePoolWithTag(PagedPool, Info->DataLength, TAG_CODE_INTEGRITY);
            if (Copy)
            {
                RtlCopyMemory(Copy, (PUCHAR)Info + Info->DataOffset, Info->DataLength);
                RootBuffers[RootCount] = Copy;
                Roots[RootCount].Der = Copy;
                Roots[RootCount].Size = Info->DataLength;
                ++RootCount;
            }
        }
    }

    if (!Verified && RootCount != 0 && NT_SUCCESS(File->Status))
        Verified = CiVerifyImageWithRoots(MiCiReadFile, File, FileSize, Now, Roots, RootCount) != 0;

    for (i = 0; i < RootCount; ++i)
        ExFreePoolWithTag(RootBuffers[i], TAG_CODE_INTEGRITY);
    ExFreePoolWithTag(Info, TAG_CODE_INTEGRITY);
    ZwClose(KeyHandle);
    return Verified;
}

NTSTATUS
MiVerifyImageSigning(
    _In_ PFILE_OBJECT FileObject,
    _Out_ PBOOLEAN VerifiedOut)
{
    MI_CI_FILE File = { FileObject, NULL, STATUS_SUCCESS };
    SIZE_T Low = 0, High = RTL_NUMBER_OF(MiSystemImageCatalog), Middle;
    LARGE_INTEGER Size, Time;
    BOOLEAN Verified = FALSE;
    ULONGLONG Extent = 0;
    UCHAR Digest[32];
    NTSTATUS Status;

    PAGED_CODE();

    *VerifiedOut = FALSE;

    Status = FsRtlGetFileSize(FileObject, &Size);
    if (!NT_SUCCESS(Status))
        return Status;

    if (Size.QuadPart <= 0)
        return STATUS_INVALID_IMAGE_FORMAT;

    File.Bounce = ExAllocatePoolWithTag(NonPagedPool, MI_CI_CHUNK, TAG_CODE_INTEGRITY);
    if (File.Bounce == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    if (!CiCatalogImage(MiCiReadFile, &File, Size.QuadPart, &Extent, NULL))
    {
        if (!NT_SUCCESS(File.Status))
        {
            ExFreePoolWithTag(File.Bounce, TAG_CODE_INTEGRITY);
            return File.Status;
        }
        Extent = 0;
    }

    while (Low < High)
    {
        Middle = Low + (High - Low) / 2;
        if (MiSystemImageCatalog[Middle].Size < Extent)
            Low = Middle + 1;
        else
            High = Middle;
    }

    if (Extent != 0 && Low < RTL_NUMBER_OF(MiSystemImageCatalog) && MiSystemImageCatalog[Low].Size == Extent)
    {
        if (!CiCatalogImage(MiCiReadFile, &File, Size.QuadPart, &Extent, Digest))
        {
            ExFreePoolWithTag(File.Bounce, TAG_CODE_INTEGRITY);
            return NT_SUCCESS(File.Status) ? STATUS_INSUFFICIENT_RESOURCES : File.Status;
        }

        while (Low < RTL_NUMBER_OF(MiSystemImageCatalog) && MiSystemImageCatalog[Low].Size == Extent)
        {
            if (RtlCompareMemory(Digest, MiSystemImageCatalog[Low].Hash, sizeof(Digest)) == sizeof(Digest))
            {
                Verified = TRUE;
                break;
            }
            ++Low;
        }
    }

    if (!Verified)
    {
        KeQuerySystemTime(&Time);
        Verified = CiVerifyMicrosoftImage(MiCiReadFile, &File, Size.QuadPart,
                                          Time.QuadPart / 10000000ULL - 11644473600ULL);
        if (!Verified && NT_SUCCESS(File.Status))
        {
            Verified = MiImageInDriverCatalogs(&File, (ULONGLONG)Size.QuadPart,
                                               Time.QuadPart / 10000000ULL - 11644473600ULL);
        }
        if (!Verified && NT_SUCCESS(File.Status))
        {
            Verified = MiVerifyOwnerTrustedImage(&File, (ULONGLONG)Size.QuadPart,
                                                 Time.QuadPart / 10000000ULL - 11644473600ULL);
        }
    }

    ExFreePoolWithTag(File.Bounce, TAG_CODE_INTEGRITY);

    if (!NT_SUCCESS(File.Status))
        return File.Status;

    *VerifiedOut = Verified;
    return STATUS_SUCCESS;
}

NTSTATUS
MiQueryImageSigning(
    _In_ PFILE_OBJECT FileObject,
    _Inout_ PLONG SigningState,
    _Out_ PLONG StateOut)
{
    LONG State = InterlockedCompareExchange(SigningState, MI_IMAGE_SIGNING_UNKNOWN, MI_IMAGE_SIGNING_UNKNOWN);
    BOOLEAN Verified;
    NTSTATUS Status;

    PAGED_CODE();

    *StateOut = MI_IMAGE_SIGNING_UNKNOWN;
    if (State == MI_IMAGE_SIGNING_UNKNOWN)
    {
        Status = MiVerifyImageSigning(FileObject, &Verified);
        if (!NT_SUCCESS(Status))
            return Status;

        State = Verified ? MI_IMAGE_SIGNING_VERIFIED : MI_IMAGE_SIGNING_UNVERIFIED;
        InterlockedCompareExchange(SigningState, State, MI_IMAGE_SIGNING_UNKNOWN);
    }

    ASSERT(State == MI_IMAGE_SIGNING_VERIFIED || State == MI_IMAGE_SIGNING_UNVERIFIED);
    *StateOut = State;
    return STATUS_SUCCESS;
}

NTSTATUS
MiValidateImageSigningPolicy(
    _In_ PFILE_OBJECT FileObject,
    _Inout_ PLONG SigningState)
{
    ULONG Policy = PsGetProcessMitigationPolicyFlags(PsGetCurrentProcess(), PSP_SIGNATURE_POLICY);
    NTSTATUS Status;
    LONG State;

    PAGED_CODE();

    if (!(Policy & 9) || ExGetPreviousMode() != UserMode)
        return STATUS_SUCCESS;

    Status = MiQueryImageSigning(FileObject, SigningState, &State);
    if (!NT_SUCCESS(Status))
        return Status;

    if (State == MI_IMAGE_SIGNING_VERIFIED || !(Policy & 1))
        return STATUS_SUCCESS;

    DPRINT1("%s (process %lu) loads only Microsoft-signed images: %wZ is refused\n",
            PsGetProcessImageFileName(PsGetCurrentProcess()),
            HandleToUlong(PsGetCurrentProcessId()),
            &FileObject->FileName);
    return STATUS_INVALID_IMAGE_HASH;
}
