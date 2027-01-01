/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     SMB 3.1.1 negotiate context, transform header, and UNC path normalization tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "drivers/filesystems/mup/smb3_codec.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

static size_t BuildMockNegotiateResponse(uint16_t Dialect, uint16_t HashAlg, uint16_t Cipher,
                                         int IncludeEncCtx, uint8_t *Buf, size_t Cap)
{
    size_t CtxOff = 128U; /* 64 hdr + 64 body, 8-byte aligned */
    size_t Pos = CtxOff;
    uint16_t CtxCount = IncludeEncCtx ? 2U : 1U;

    memset(Buf, 0, Cap);
    Buf[0] = 0xFEU; Buf[1] = 'S'; Buf[2] = 'M'; Buf[3] = 'B';
    PutLe16(Buf + 4U, 64U);
    PutLe16(Buf + 12U, SMB2_CMD_NEGOTIATE);

    PutLe16(Buf + 64U, 65U); /* StructureSize */
    PutLe16(Buf + 66U, SMB2_NEGOTIATE_SIGNING_ENABLED | SMB2_NEGOTIATE_SIGNING_REQUIRED);
    PutLe16(Buf + 68U, Dialect);
    PutLe16(Buf + 70U, Dialect == SMB2_DIALECT_311 ? CtxCount : 0U);
    memset(Buf + 72U, 0xA5, 16U); /* ServerGuid */
    PutLe32(Buf + 88U, SMB2_GLOBAL_CAP_ENCRYPTION | SMB2_GLOBAL_CAP_LARGE_MTU);
    PutLe32(Buf + 92U, 8U * 1024U * 1024U);
    PutLe32(Buf + 96U, 8U * 1024U * 1024U);
    PutLe32(Buf + 100U, 8U * 1024U * 1024U);
    PutLe32(Buf + 124U, Dialect == SMB2_DIALECT_311 ? (uint32_t)CtxOff : 0U);

    if (Dialect != SMB2_DIALECT_311)
        return 128U;

    /* Preauth context */
    PutLe16(Buf + Pos, SMB2_CTX_PREAUTH_INTEGRITY);
    PutLe16(Buf + Pos + 2U, 38U);
    Pos += 8U;
    PutLe16(Buf + Pos, 1U);
    PutLe16(Buf + Pos + 2U, 32U);
    PutLe16(Buf + Pos + 4U, HashAlg);
    memset(Buf + Pos + 6U, 0x5A, 32U);
    Pos += 38U;

    if (IncludeEncCtx)
    {
        Pos = Align8(Pos);
        PutLe16(Buf + Pos, SMB2_CTX_ENCRYPTION_CAPS);
        PutLe16(Buf + Pos + 2U, 4U);
        Pos += 8U;
        PutLe16(Buf + Pos, 1U);
        PutLe16(Buf + Pos + 2U, Cipher);
        Pos += 4U;
    }

    return Pos;
}

int main(void)
{
    uint8_t Guid[16];
    uint8_t Salt[32];
    uint8_t Wire[512];
    size_t Len;
    SMB3_NEGOTIATE_RESULT Res;
    SMB3_TRANSFORM_HEADER TxIn, TxOut;
    SMB3_UNC_PARTS Unc;

    memset(Guid, 0x11, sizeof(Guid));
    memset(Salt, 0x22, sizeof(Salt));

    /* 1. Encode SMB 3.1.1 Negotiate Request with encryption & preauth contexts */
    CHECK(Smb3EncodeNegotiateRequest(1ULL, NULL, Salt, SMB2_NEGOTIATE_SIGNING_ENABLED, 0U, 1, Wire, sizeof(Wire)) == 0U);
    CHECK(Smb3EncodeNegotiateRequest(1ULL, Guid, Salt, SMB2_NEGOTIATE_SIGNING_ENABLED, 0U, 1, Wire, 100U) == 0U);

    Len = Smb3EncodeNegotiateRequest(7ULL, Guid, Salt, SMB2_NEGOTIATE_SIGNING_ENABLED,
                                     SMB2_GLOBAL_CAP_LARGE_MTU, 1, Wire, sizeof(Wire));
    CHECK(Len > 160U);
    CHECK(Wire[0] == 0xFEU && Wire[1] == 'S' && Wire[2] == 'M' && Wire[3] == 'B');
    CHECK(GetLe64(Wire + 24U) == 7ULL);
    CHECK(GetLe16(Wire + 64U) == 36U);
    CHECK(GetLe16(Wire + 66U) == 5U);
    CHECK(GetLe16(Wire + 96U) == 2U); /* 2 negotiate contexts */
    CHECK((GetLe32(Wire + 92U) & 7U) == 0U); /* 8-byte aligned context offset */

    /* Without encryption: only 1 context */
    Len = Smb3EncodeNegotiateRequest(8ULL, Guid, Salt, SMB2_NEGOTIATE_SIGNING_ENABLED,
                                     SMB2_GLOBAL_CAP_LARGE_MTU, 0, Wire, sizeof(Wire));
    CHECK(Len > 120U && GetLe16(Wire + 96U) == 1U);

    /* 2. Parse SMB 3.1.1 Negotiate Response (SHA-512 + AES-256-GCM) */
    Len = BuildMockNegotiateResponse(SMB2_DIALECT_311, SMB2_HASH_SHA512, SMB2_CIPHER_AES_256_GCM, 1, Wire, sizeof(Wire));
    CHECK(Smb3ParseNegotiateResponse(Wire, Len, &Res) == 1);
    CHECK(Res.DialectRevision == SMB2_DIALECT_311);
    CHECK(Res.HasPreauthContext == 1 && Res.PreauthHashAlg == SMB2_HASH_SHA512);
    CHECK(Res.HasEncryptionContext == 1 && Res.EncryptionCipher == SMB2_CIPHER_AES_256_GCM);
    CHECK(Res.MaxReadSize == 8U * 1024U * 1024U);

    /* Truncated context must fail cleanly */
    CHECK(Smb3ParseNegotiateResponse(Wire, Len - 2U, &Res) == 0);
    /* Misaligned context offset must fail */
    PutLe32(Wire + 124U, 129U);
    CHECK(Smb3ParseNegotiateResponse(Wire, Len, &Res) == 0);
    /* Bad magic must fail */
    Wire[0] = 0xFFU;
    CHECK(Smb3ParseNegotiateResponse(Wire, Len, &Res) == 0);

    /* SMB 3.0.2 response (no negotiate contexts) succeeds */
    Len = BuildMockNegotiateResponse(SMB2_DIALECT_302, 0U, 0U, 0, Wire, sizeof(Wire));
    CHECK(Smb3ParseNegotiateResponse(Wire, Len, &Res) == 1);
    CHECK(Res.DialectRevision == SMB2_DIALECT_302 && Res.HasPreauthContext == 0);

    /* 3. SMB 3.1.1 Transform Header encode/parse + mutation guards */
    memset(&TxIn, 0, sizeof(TxIn));
    memset(TxIn.Signature, 0xCC, sizeof(TxIn.Signature));
    memset(TxIn.Nonce, 0xDD, sizeof(TxIn.Nonce));
    TxIn.OriginalMessageSize = 64U;
    TxIn.Flags = SMB2_TRANSFORM_FLAG_ENCRYPTED;
    TxIn.SessionId = 0x0102030405060708ULL;

    CHECK(Smb3EncodeTransformHeader(&TxIn, Wire, SMB2_TRANSFORM_HDR_SIZE - 1U) == 0U);
    Len = Smb3EncodeTransformHeader(&TxIn, Wire, sizeof(Wire));
    CHECK(Len == SMB2_TRANSFORM_HDR_SIZE);
    memset(Wire + SMB2_TRANSFORM_HDR_SIZE, 0xEE, 64U);

    CHECK(Smb3ParseTransformHeader(Wire, SMB2_TRANSFORM_HDR_SIZE + 64U, &TxOut) == 1);
    CHECK(TxOut.SessionId == 0x0102030405060708ULL && TxOut.OriginalMessageSize == 64U);
    CHECK(memcmp(TxOut.Signature, TxIn.Signature, 16U) == 0);
    CHECK(memcmp(TxOut.Nonce, TxIn.Nonce, 16U) == 0);

    /* Truncated encrypted payload must fail */
    CHECK(Smb3ParseTransformHeader(Wire, SMB2_TRANSFORM_HDR_SIZE + 63U, &TxOut) == 0);
    /* Zero session ID rejected */
    TxIn.SessionId = 0ULL;
    CHECK(Smb3EncodeTransformHeader(&TxIn, Wire, sizeof(Wire)) == 0U);

    /* 4. UNC normalization & path-traversal rejection */
    CHECK(Smb3NormalizeUncPath("\\\\filesrv01\\public\\docs\\.\\sub\\..\\report.pdf", &Unc) == 1);
    CHECK(strcmp(Unc.Server, "filesrv01") == 0);
    CHECK(strcmp(Unc.Share, "public") == 0);
    CHECK(strcmp(Unc.RelPath, "docs\\report.pdf") == 0);

    /* Escaping share root via '..' must be rejected */
    CHECK(Smb3NormalizeUncPath("\\\\filesrv01\\public\\..\\secret", &Unc) == 0);
    /* Missing share rejected */
    CHECK(Smb3NormalizeUncPath("\\\\filesrv01\\", &Unc) == 0);
    /* Non-UNC rejected */
    CHECK(Smb3NormalizeUncPath("C:\\Windows\\System32", &Unc) == 0);

    if (Failures)
    {
        fprintf(stderr, "t_smb3_negotiate: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
