/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Deterministic ASan/UBSan corpus fuzzer for RTL binary ACL parsing and manipulation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "sdk/lib/rtl/acl.c"
#include <hostcheck.h>

static ULONGLONG FuzzState = 0xA0761D6478BD642FULL;

static ULONG FuzzNext(VOID)
{
    ULONGLONG x = FuzzState;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    FuzzState = x;
    return (ULONG)((x * 0x2545F4914F6CDD1DULL) >> 32);
}

KPROCESSOR_MODE NTAPI RtlpGetMode(VOID) { return UserMode; }
VOID NTAPI RtlpSetMode(KPROCESSOR_MODE Mode) { (void)Mode; }
VOID FASTCALL CHECK_PAGED_CODE_RTL(_In_ char *File, _In_ int Line) { (void)File; (void)Line; }
BOOLEAN NTAPI RtlValidSid(_In_ PSID Sid)
{
    PISID S = (PISID)Sid;
    return S != NULL && S->Revision == SID_REVISION && S->SubAuthorityCount <= SID_MAX_SUB_AUTHORITIES;
}

ULONG NTAPI RtlLengthSid(_In_ PSID Sid)
{
    PISID S = (PISID)Sid;
    return (ULONG)(FIELD_OFFSET(SID, SubAuthority) + S->SubAuthorityCount * sizeof(ULONG));
}

NTSTATUS NTAPI RtlCopySid(_In_ ULONG DestinationSidLength, _Out_writes_bytes_(DestinationSidLength) PSID DestinationSid, _In_ PSID SourceSid)
{
    ULONG Len = RtlLengthSid(SourceSid);
    if (DestinationSidLength < Len) return STATUS_BUFFER_TOO_SMALL;
    RtlCopyMemory(DestinationSid, SourceSid, Len);
    return STATUS_SUCCESS;
}

int main(void)
{
    UCHAR Raw[256];
    UCHAR SidBuf[16];
    PISID TestSid = (PISID)SidBuf;
    ULONG Iter;

    /* Valid S-1-1-0 SID */
    RtlZeroMemory(SidBuf, sizeof(SidBuf));
    TestSid->Revision = SID_REVISION;
    TestSid->SubAuthorityCount = 1;
    TestSid->IdentifierAuthority.Value[5] = 1;
    TestSid->SubAuthority[0] = 0;

    /* 1. Fuzz 1,500 adversarial raw ACL byte blobs through RtlValidAcl / RtlQueryInformationAcl / RtlGetAce */
    for (Iter = 0; Iter < 1500; ++Iter)
    {
        PACL Acl = (PACL)Raw;
        ULONG i;
        BOOLEAN Valid;
        ACL_SIZE_INFORMATION SizeInfo;
        ACL_REVISION_INFORMATION RevInfo;
        PVOID Ace = NULL;

        for (i = 0; i < sizeof(Raw); i += 4)
        {
            ULONG v = FuzzNext();
            memcpy(&Raw[i], &v, 4);
        }

        /* Bias some iterations toward near-valid headers to exercise deeper ACE walking */
        if (Iter % 3 != 0)
        {
            Acl->AclRevision = (UCHAR)(ACL_REVISION + (FuzzNext() % 4));
            Acl->Sbz1 = 0;
            Acl->AclSize = (USHORT)((FuzzNext() % 64) * 4);
            if (Acl->AclSize > sizeof(Raw)) Acl->AclSize = sizeof(Raw);
            Acl->AceCount = (USHORT)(FuzzNext() % 12);
            Acl->Sbz2 = 0;
        }
        else if (Acl->AclSize > sizeof(Raw))
        {
            Acl->AclSize = (USHORT)(FuzzNext() % (sizeof(Raw) + 1));
        }

        Valid = RtlValidAcl(Acl);
        if (Valid)
        {
            HOST_CHECK(Acl->AclSize >= sizeof(ACL) && Acl->AclSize <= sizeof(Raw));
            HOST_CHECK(RtlQueryInformationAcl(Acl, &SizeInfo, sizeof(SizeInfo), AclSizeInformation) == STATUS_SUCCESS);
            HOST_CHECK(SizeInfo.AceCount == Acl->AceCount);
            HOST_CHECK(SizeInfo.AclBytesInUse + SizeInfo.AclBytesFree == Acl->AclSize);
            HOST_CHECK(RtlQueryInformationAcl(Acl, &RevInfo, sizeof(RevInfo), AclRevisionInformation) == STATUS_SUCCESS);
            for (i = 0; i < Acl->AceCount; ++i)
                HOST_CHECK(RtlGetAce(Acl, i, &Ace) == STATUS_SUCCESS && Ace != NULL);
            HOST_CHECK(RtlGetAce(Acl, Acl->AceCount, &Ace) == STATUS_INVALID_PARAMETER);
        }
    }

    /* 2. Fuzz valid ACL create / add / delete sequences under boundary sizes */
    for (Iter = 0; Iter < 200; ++Iter)
    {
        USHORT AclBytes = (USHORT)(sizeof(ACL) + (FuzzNext() % (sizeof(Raw) - sizeof(ACL))));
        PACL Acl = (PACL)Raw;
        ULONG Ops;

        if (!NT_SUCCESS(RtlCreateAcl(Acl, AclBytes, ACL_REVISION)))
            continue;
        HOST_CHECK(RtlValidAcl(Acl));

        for (Ops = 0; Ops < 10; ++Ops)
        {
            if (FuzzNext() & 1)
            {
                RtlAddAccessAllowedAce(Acl, ACL_REVISION, FuzzNext(), TestSid);
            }
            else if (Acl->AceCount > 0)
            {
                HOST_CHECK(RtlDeleteAce(Acl, FuzzNext() % Acl->AceCount) == STATUS_SUCCESS);
            }
            HOST_CHECK(RtlValidAcl(Acl));
        }
    }

    return HOST_CHECK_DONE();
}
