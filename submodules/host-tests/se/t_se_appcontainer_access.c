/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify strict AppContainer/LowBox capability-SID, package-SID, LPAC, and traverse enforcement
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <ntoskrnl.h>
#include <string.h>

static BOOLEAN MockAllPackages = TRUE;
static LONG MockTokenLocks = 0;

/* Include real production kernel security modules */
#include "ntos/se/seaccesschk.c"
#include "ntos/se/sesid.c"
#include <hostrt.h>

/* Minimal deterministic stubs for external kernel routines called by seaccesschk.c / sesid.c */
VOID FASTCALL CHECK_PAGED_CODE_RTL(char *File, int Line) { (void)File; (void)Line; }

VOID NTAPI SeLockSubjectContext(_In_ PSECURITY_SUBJECT_CONTEXT SubjectContext) { (void)SubjectContext; }
VOID NTAPI SeUnlockSubjectContext(_In_ PSECURITY_SUBJECT_CONTEXT SubjectContext) { (void)SubjectContext; }
VOID NTAPI SeFreePrivileges(_In_ PPRIVILEGE_SET Privileges) { (void)Privileges; }

ULONG NTAPI SepGetTokenIntegrityRid(_In_ PACCESS_TOKEN _Token)
{
    PTOKEN Token = (PTOKEN)_Token;
    PSID Sid;
    UCHAR Count;
    if (!Token || Token->IntegrityLevelIndex >= Token->UserAndGroupCount)
        return SECURITY_MANDATORY_MEDIUM_RID;
    Sid = Token->UserAndGroups[Token->IntegrityLevelIndex].Sid;
    Count = *RtlSubAuthorityCountSid(Sid);
    if (Count == 0)
        return SECURITY_MANDATORY_MEDIUM_RID;
    return *RtlSubAuthoritySid(Sid, Count - 1);
}

BOOLEAN SepAnswersToAllPackages(_In_ PTOKEN Token)
{
    (void)Token;
    return MockAllPackages;
}

BOOLEAN SepQueryProcUnique(_In_ PTOKEN Token, _Out_writes_(2) PULONG64 Values)
{
    (void)Token;
    Values[0] = 0;
    Values[1] = 0;
    return FALSE;
}

VOID SepAcquireTokenLockShared(_In_ PTOKEN Token)
{
    (void)Token;
    MockTokenLocks++;
}

VOID SepReleaseTokenLock(_In_ PTOKEN Token)
{
    (void)Token;
    HOST_CHECK(MockTokenLocks > 0);
    MockTokenLocks--;
}

ULONG NTAPI ExIsResourceAcquiredSharedLite(_In_ PERESOURCE Resource)
{
    (void)Resource;
    return (ULONG)(MockTokenLocks > 0);
}

NTSTATUS NTAPI SePrivilegePolicyCheck(
    _Inout_ PACCESS_MASK DesiredAccess,
    _Inout_ PACCESS_MASK GrantedAccess,
    _In_ PSECURITY_SUBJECT_CONTEXT SubjectContext,
    _In_ PTOKEN Token,
    _Out_opt_ PPRIVILEGE_SET *OutPrivilegeSet,
    _In_ KPROCESSOR_MODE PreviousMode)
{
    (void)DesiredAccess; (void)GrantedAccess; (void)SubjectContext;
    (void)Token; (void)OutPrivilegeSet; (void)PreviousMode;
    return STATUS_SUCCESS;
}

PGUID SepGetObjectTypeGuidFromAce(_In_ PACE Ace, _In_ BOOLEAN Deny)
{
    (void)Ace; (void)Deny;
    return NULL;
}

BOOLEAN SepObjectTypeGuidInList(
    _In_ POBJECT_TYPE_LIST_INTERNAL List,
    _In_ ULONG Length,
    _In_ PGUID Guid,
    _Out_ PULONG Index)
{
    (void)List; (void)Length; (void)Guid;
    *Index = 0;
    return FALSE;
}

NTSTATUS SeCaptureObjectTypeList(
    _In_opt_ POBJECT_TYPE_LIST List,
    _In_ ULONG Length,
    _In_ KPROCESSOR_MODE Mode,
    _Out_ POBJECT_TYPE_LIST_INTERNAL *Captured)
{
    (void)List; (void)Length; (void)Mode;
    *Captured = NULL;
    return STATUS_SUCCESS;
}

VOID SeReleaseObjectTypeList(_In_ POBJECT_TYPE_LIST_INTERNAL List, _In_ KPROCESSOR_MODE Mode)
{
    (void)List; (void)Mode;
}

/* Minimal self-contained SID / ACL / SD helpers for exact deterministic tests */
ULONG NTAPI RtlLengthRequiredSid(_In_ ULONG SubAuthorityCount)
{
    return (ULONG)(FIELD_OFFSET(SID, SubAuthority) + SubAuthorityCount * sizeof(ULONG));
}

ULONG NTAPI RtlLengthSid(_In_ PSID Sid)
{
    return RtlLengthRequiredSid(((PISID)Sid)->SubAuthorityCount);
}

PUCHAR NTAPI RtlSubAuthorityCountSid(_In_ PSID Sid)
{
    return &((PISID)Sid)->SubAuthorityCount;
}

PULONG NTAPI RtlSubAuthoritySid(_In_ PSID Sid, _In_ ULONG SubAuthority)
{
    return &((PISID)Sid)->SubAuthority[SubAuthority];
}

BOOLEAN NTAPI RtlEqualSid(_In_ PSID Sid1, _In_ PSID Sid2)
{
    PISID S1 = (PISID)Sid1;
    PISID S2 = (PISID)Sid2;
    ULONG Len;

    if (!S1 || !S2)
        return FALSE;
    if (S1->Revision != S2->Revision || S1->SubAuthorityCount != S2->SubAuthorityCount)
        return FALSE;
    Len = RtlLengthRequiredSid(S1->SubAuthorityCount);
    return memcmp(S1, S2, Len) == 0;
}

PSID_AND_ATTRIBUTES NTAPI RtlSidHashLookup(_In_ PSID_AND_ATTRIBUTES_HASH Hash, _In_ PSID Sid)
{
    ULONG i;
    if (!Hash || !Sid)
        return NULL;
    for (i = 0; i < Hash->SidCount; ++i)
    {
        if (RtlEqualSid(Hash->SidAttr[i].Sid, Sid))
            return &Hash->SidAttr[i];
    }
    return NULL;
}

VOID NTAPI RtlMapGenericMask(_Inout_ PACCESS_MASK AccessMask, _In_ PGENERIC_MAPPING Mapping)
{
    if (*AccessMask & GENERIC_READ) *AccessMask |= Mapping->GenericRead;
    if (*AccessMask & GENERIC_WRITE) *AccessMask |= Mapping->GenericWrite;
    if (*AccessMask & GENERIC_EXECUTE) *AccessMask |= Mapping->GenericExecute;
    if (*AccessMask & GENERIC_ALL) *AccessMask |= Mapping->GenericAll;
    *AccessMask &= ~(GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE | GENERIC_ALL);
}

NTSTATUS NTAPI RtlGetOwnerSecurityDescriptor(_In_ PSECURITY_DESCRIPTOR Sd, _Out_ PSID *Owner, _Out_ PBOOLEAN Defaulted)
{
    PISECURITY_DESCRIPTOR D = (PISECURITY_DESCRIPTOR)Sd;
    *Owner = D->Owner;
    *Defaulted = FALSE;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI RtlGetGroupSecurityDescriptor(_In_ PSECURITY_DESCRIPTOR Sd, _Out_ PSID *Group, _Out_ PBOOLEAN Defaulted)
{
    PISECURITY_DESCRIPTOR D = (PISECURITY_DESCRIPTOR)Sd;
    *Group = D->Group;
    *Defaulted = FALSE;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI RtlGetDaclSecurityDescriptor(_In_ PSECURITY_DESCRIPTOR Sd, _Out_ PBOOLEAN Present, _Out_ PACL *Dacl, _Out_ PBOOLEAN Defaulted)
{
    PISECURITY_DESCRIPTOR D = (PISECURITY_DESCRIPTOR)Sd;
    *Present = (D->Control & SE_DACL_PRESENT) != 0;
    *Dacl = *Present ? D->Dacl : NULL;
    *Defaulted = FALSE;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI RtlGetSaclSecurityDescriptor(_In_ PSECURITY_DESCRIPTOR Sd, _Out_ PBOOLEAN Present, _Out_ PACL *Sacl, _Out_ PBOOLEAN Defaulted)
{
    PISECURITY_DESCRIPTOR D = (PISECURITY_DESCRIPTOR)Sd;
    *Present = (D->Control & SE_SACL_PRESENT) != 0;
    *Sacl = *Present ? D->Sacl : NULL;
    *Defaulted = FALSE;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI RtlGetAce(_In_ PACL Acl, _In_ ULONG AceIndex, _Out_ PVOID *Ace)
{
    PUCHAR Cur;
    ULONG i;
    if (!Acl || AceIndex >= Acl->AceCount)
        return STATUS_INVALID_PARAMETER;
    Cur = (PUCHAR)(Acl + 1);
    for (i = 0; i < AceIndex; ++i)
        Cur += ((PACE_HEADER)Cur)->AceSize;
    *Ace = Cur;
    return STATUS_SUCCESS;
}

typedef struct _TEST_SID
{
    UCHAR Revision;
    UCHAR SubAuthorityCount;
    SID_IDENTIFIER_AUTHORITY IdentifierAuthority;
    ULONG SubAuthority[8];
} TEST_SID;

static void MakeSid(TEST_SID *Out, UCHAR AuthLastByte, UCHAR Count, ULONG r0, ULONG r1, ULONG r2)
{
    memset(Out, 0, sizeof(*Out));
    Out->Revision = SID_REVISION;
    Out->SubAuthorityCount = Count;
    Out->IdentifierAuthority.Value[5] = AuthLastByte;
    if (Count > 0) Out->SubAuthority[0] = r0;
    if (Count > 1) Out->SubAuthority[1] = r1;
    if (Count > 2) Out->SubAuthority[2] = r2;
}

typedef struct _TEST_ACL_BUF
{
    ACL Header;
    UCHAR Data[1024];
} TEST_ACL_BUF;

static void InitTestAcl(TEST_ACL_BUF *Buf)
{
    memset(Buf, 0, sizeof(*Buf));
    Buf->Header.AclRevision = ACL_REVISION;
    Buf->Header.AclSize = sizeof(ACL);
}

static void AddSimpleAce(TEST_ACL_BUF *Buf, UCHAR AceType, ACCESS_MASK Mask, PSID Sid)
{
    ULONG SidLen = RtlLengthSid(Sid);
    USHORT AceSize = (USHORT)(FIELD_OFFSET(ACCESS_ALLOWED_ACE, SidStart) + SidLen);
    PACCESS_ALLOWED_ACE Ace = (PACCESS_ALLOWED_ACE)((PUCHAR)Buf + Buf->Header.AclSize);

    Ace->Header.AceType = AceType;
    Ace->Header.AceFlags = 0;
    Ace->Header.AceSize = AceSize;
    Ace->Mask = Mask;
    memcpy(&Ace->SidStart, Sid, SidLen);
    Buf->Header.AclSize = (USHORT)(Buf->Header.AclSize + AceSize);
    Buf->Header.AceCount++;
}

int main(void)
{
    TEST_SID WorldSid, OwnerRightsSid, UserSid, LowIntegritySid, MedIntegritySid;
    TEST_SID AllAppPkgSid, AllRestrictedAppPkgSid;
    TEST_SID PkgASid, PkgBSid, CapNetSid, CapDocsSid, RestrictedSid;
    GENERIC_MAPPING FileMap = { FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS };
    SID_AND_ATTRIBUTES NormalGroups[2];
    SID_AND_ATTRIBUTES LowBoxGroups[2];
    SID_AND_ATTRIBUTES RestrictedGroups[1];
    SID_AND_ATTRIBUTES CapsA[2];
    TOKEN NormalToken, AppContainerA, AppContainerB, RestrictedToken;
    SECURITY_SUBJECT_CONTEXT Subj;
    SECURITY_DESCRIPTOR Sd;
    TEST_ACL_BUF Dacl;
    ACCESS_STATE AccessState;
    ACCESS_MASK Granted = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    /* Initialize well-known SIDs referenced by ntos/se */
    MakeSid(&WorldSid, 1, 1, 0, 0, 0);                 /* S-1-1-0 Everyone */
    MakeSid(&OwnerRightsSid, 3, 1, 4, 0, 0);           /* S-1-3-4 Owner Rights */
    MakeSid(&UserSid, 5, 2, 21, 1001, 0);              /* User */
    MakeSid(&LowIntegritySid, 16, 1, SECURITY_MANDATORY_LOW_RID, 0, 0);
    MakeSid(&MedIntegritySid, 16, 1, SECURITY_MANDATORY_MEDIUM_RID, 0, 0);
    MakeSid(&AllAppPkgSid, 15, 2, 2, 1, 0);            /* S-1-15-2-1 ALL APPLICATION PACKAGES */
    MakeSid(&AllRestrictedAppPkgSid, 15, 2, 2, 2, 0);  /* S-1-15-2-2 ALL RESTRICTED APP PACKAGES */
    MakeSid(&PkgASid, 15, 3, 2, 100, 200);             /* Package A */
    MakeSid(&PkgBSid, 15, 3, 2, 100, 999);             /* Package B */
    MakeSid(&CapNetSid, 15, 2, 3, 1, 0);               /* Capability: InternetClient */
    MakeSid(&CapDocsSid, 15, 2, 3, 2, 0);              /* Capability: DocumentsLibrary */
    MakeSid(&RestrictedSid, 5, 1, 12, 0, 0);           /* Restricted Code */

    SeWorldSid = &WorldSid;
    SeOwnerRightsSid = &OwnerRightsSid;
    SeAllAppPackagesSid = &AllAppPkgSid;
    SeAllRestrictedAppPackagesSid = &AllRestrictedAppPkgSid;

    /* Set up Normal Token (Medium Integrity) */
    NormalGroups[0].Sid = &UserSid;
    NormalGroups[0].Attributes = SE_GROUP_ENABLED;
    NormalGroups[1].Sid = &WorldSid;
    NormalGroups[1].Attributes = SE_GROUP_ENABLED;

    memset(&NormalToken, 0, sizeof(NormalToken));
    NormalToken.TokenType = TokenPrimary;
    NormalToken.UserAndGroups = NormalGroups;
    NormalToken.UserAndGroupCount = 2;
    NormalToken.SidHash.SidCount = 2;
    NormalToken.SidHash.SidAttr = NormalGroups;
    NormalToken.IntegrityLevelIndex = 0; /* unused when MandatoryPolicy == 0 */

    /* Set up AppContainer A (LowBox, Package A, Capability InternetClient enabled, Docs disabled, Low Integrity) */
    LowBoxGroups[0].Sid = &UserSid;
    LowBoxGroups[0].Attributes = SE_GROUP_ENABLED;
    LowBoxGroups[1].Sid = &WorldSid;
    LowBoxGroups[1].Attributes = SE_GROUP_ENABLED;

    CapsA[0].Sid = &CapNetSid;
    CapsA[0].Attributes = SE_GROUP_ENABLED;
    CapsA[1].Sid = &CapDocsSid;
    CapsA[1].Attributes = 0; /* Disabled capability must NOT grant access */

    memset(&AppContainerA, 0, sizeof(AppContainerA));
    AppContainerA.TokenType = TokenPrimary;
    AppContainerA.UserAndGroups = LowBoxGroups;
    AppContainerA.UserAndGroupCount = 2;
    AppContainerA.SidHash.SidCount = 2;
    AppContainerA.SidHash.SidAttr = LowBoxGroups;
    AppContainerA.Package = &PkgASid;
    AppContainerA.Capabilities = CapsA;
    AppContainerA.CapabilityCount = 2;
    AppContainerA.CapabilitiesHash.SidCount = 2;
    AppContainerA.CapabilitiesHash.SidAttr = CapsA;
    AppContainerA.MandatoryPolicy = TOKEN_MANDATORY_POLICY_NO_WRITE_UP;
    /* Point integrity index to LowIntegritySid via extra slot */
    {
        static SID_AND_ATTRIBUTES LowGroupsWithIl[3];
        LowGroupsWithIl[0] = LowBoxGroups[0];
        LowGroupsWithIl[1] = LowBoxGroups[1];
        LowGroupsWithIl[2].Sid = &LowIntegritySid;
        LowGroupsWithIl[2].Attributes = SE_GROUP_INTEGRITY | SE_GROUP_INTEGRITY_ENABLED;
        AppContainerA.UserAndGroups = LowGroupsWithIl;
        AppContainerA.UserAndGroupCount = 3;
        AppContainerA.SidHash.SidCount = 3;
        AppContainerA.SidHash.SidAttr = LowGroupsWithIl;
        AppContainerA.IntegrityLevelIndex = 2;
    }

    /* Set up AppContainer B (Package B, zero capabilities) */
    AppContainerB = AppContainerA;
    AppContainerB.Package = &PkgBSid;
    AppContainerB.Capabilities = NULL;
    AppContainerB.CapabilityCount = 0;
    AppContainerB.CapabilitiesHash.SidCount = 0;
    AppContainerB.CapabilitiesHash.SidAttr = NULL;

    /* Set up Restricted Token */
    RestrictedGroups[0].Sid = &RestrictedSid;
    RestrictedGroups[0].Attributes = SE_GROUP_ENABLED;
    RestrictedToken = NormalToken;
    RestrictedToken.RestrictedSids = RestrictedGroups;
    RestrictedToken.RestrictedSidCount = 1;
    RestrictedToken.RestrictedSidHash.SidCount = 1;
    RestrictedToken.RestrictedSidHash.SidAttr = RestrictedGroups;

    /* Base Security Descriptor: Owner = UserSid, Group = UserSid, DACL = Everyone: FILE_TRAVERSE | FILE_READ_DATA */
    memset(&Sd, 0, sizeof(Sd));
    Sd.Revision = SECURITY_DESCRIPTOR_REVISION;
    Sd.Control = SE_DACL_PRESENT;
    Sd.Owner = &UserSid;
    Sd.Group = &UserSid;
    Sd.Dacl = &Dacl.Header;

    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_TRAVERSE | FILE_READ_DATA, &WorldSid);

    /* 1. SeFastTraverseCheck MUST NOT bypass AppContainer/LowBox or Restricted tokens */
    memset(&AccessState, 0, sizeof(AccessState));
    AccessState.SubjectSecurityContext.PrimaryToken = &NormalToken;
    HOST_CHECK(SeFastTraverseCheck(&Sd, &AccessState, FILE_TRAVERSE, UserMode) == TRUE);

    /* Negative security test: AppContainer (LowBox) cannot use fast-traverse shortcut */
    AccessState.SubjectSecurityContext.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeFastTraverseCheck(&Sd, &AccessState, FILE_TRAVERSE, UserMode) == FALSE);

    /* Negative security test: Restricted token cannot use fast-traverse shortcut */
    AccessState.SubjectSecurityContext.PrimaryToken = &RestrictedToken;
    HOST_CHECK(SeFastTraverseCheck(&Sd, &AccessState, FILE_TRAVERSE, UserMode) == FALSE);

    /* Negative security test: NULL DACL still forces full check for LowBox token */
    Sd.Dacl = NULL;
    AccessState.SubjectSecurityContext.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeFastTraverseCheck(&Sd, &AccessState, FILE_TRAVERSE, UserMode) == FALSE);
    AccessState.SubjectSecurityContext.PrimaryToken = &NormalToken;
    HOST_CHECK(SeFastTraverseCheck(&Sd, &AccessState, FILE_TRAVERSE, UserMode) == TRUE);
    Sd.Dacl = &Dacl.Header;

    /* 2. SeAccessCheck: Everyone-only DACL grants Normal token, DENIES AppContainer with STATUS_ACCESS_DENIED */
    memset(&Subj, 0, sizeof(Subj));
    Subj.PrimaryToken = &NormalToken;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == TRUE);
    HOST_CHECK(Status == STATUS_SUCCESS && Granted == FILE_READ_DATA);

    Subj.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED && Granted == 0);

    /* 3. Package-SID isolation: PackageA granted, PackageB DENIED (cross-package escape blocked) */
    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA | FILE_WRITE_DATA, &WorldSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA | FILE_WRITE_DATA, &PkgASid);

    Subj.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == TRUE);
    HOST_CHECK(Status == STATUS_SUCCESS && Granted == FILE_READ_DATA);

    /* Negative MIC test: Low-integrity AppContainerA cannot WRITE unlabeled (Medium) object even with PackageA ACE */
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_WRITE_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED && Granted == 0);

    /* Negative cross-package escape test: PackageB denied PackageA's object */
    Subj.PrimaryToken = &AppContainerB;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED && Granted == 0);

    /* 4. Capability-SID matching: enabled CapNet grants, disabled CapDocs and missing capability DENY */
    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &WorldSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &CapNetSid);
    Subj.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == TRUE);
    Subj.PrimaryToken = &AppContainerB;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED);

    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &WorldSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &CapDocsSid); /* disabled in AppContainerA */
    Subj.PrimaryToken = &AppContainerA;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED);

    /* 5. LPAC (WIN://NOALLAPPPKG): denied ALL APPLICATION PACKAGES, permitted ALL RESTRICTED APP PACKAGES */
    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &WorldSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &AllAppPkgSid);
    MockAllPackages = TRUE;
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == TRUE);
    MockAllPackages = FALSE; /* LPAC */
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED);

    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &WorldSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &AllRestrictedAppPkgSid);
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == TRUE);

    /* 6. Explicit DENY capability ACE overrides ALLOW AllAppPackages */
    MockAllPackages = TRUE;
    InitTestAcl(&Dacl);
    AddSimpleAce(&Dacl, ACCESS_DENIED_ACE_TYPE, FILE_READ_DATA, &CapNetSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &AllAppPkgSid);
    AddSimpleAce(&Dacl, ACCESS_ALLOWED_ACE_TYPE, FILE_READ_DATA, &WorldSid);
    HOST_CHECK(SeAccessCheck(&Sd, &Subj, TRUE, FILE_READ_DATA, 0, NULL, &FileMap, UserMode, &Granted, &Status) == FALSE);
    HOST_CHECK(Status == STATUS_ACCESS_DENIED && Granted == 0);
    HOST_CHECK(MockTokenLocks == 0);

    return HOST_CHECK_DONE();
}
