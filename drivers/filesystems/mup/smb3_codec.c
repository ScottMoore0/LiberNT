/*
 * PROJECT:     LiberNT Multiple UNC Provider (mup.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room SMB 3.1.1 negotiate context, transform header, and UNC codec (MS-SMB2)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "smb3_codec.h"

static void PutLe16(uint8_t *Buf, uint16_t Val)
{
    Buf[0] = (uint8_t)(Val & 0xFFU);
    Buf[1] = (uint8_t)((Val >> 8) & 0xFFU);
}

static void PutLe32(uint8_t *Buf, uint32_t Val)
{
    Buf[0] = (uint8_t)(Val & 0xFFU);
    Buf[1] = (uint8_t)((Val >> 8) & 0xFFU);
    Buf[2] = (uint8_t)((Val >> 16) & 0xFFU);
    Buf[3] = (uint8_t)((Val >> 24) & 0xFFU);
}

static void PutLe64(uint8_t *Buf, uint64_t Val)
{
    PutLe32(Buf, (uint32_t)(Val & 0xFFFFFFFFULL));
    PutLe32(Buf + 4U, (uint32_t)(Val >> 32));
}

static uint16_t GetLe16(const uint8_t *Buf)
{
    return (uint16_t)((uint16_t)Buf[0] | ((uint16_t)Buf[1] << 8));
}

static uint32_t GetLe32(const uint8_t *Buf)
{
    return (uint32_t)Buf[0] |
           ((uint32_t)Buf[1] << 8) |
           ((uint32_t)Buf[2] << 16) |
           ((uint32_t)Buf[3] << 24);
}

static uint64_t GetLe64(const uint8_t *Buf)
{
    return (uint64_t)GetLe32(Buf) | ((uint64_t)GetLe32(Buf + 4U) << 32);
}

static size_t Align8(size_t Value)
{
    return (Value + 7U) & ~(size_t)7U;
}

size_t Smb3EncodeNegotiateRequest(uint64_t MessageId,
                                  const uint8_t ClientGuid[16],
                                  const uint8_t Salt[32],
                                  uint16_t SecurityMode,
                                  uint32_t Capabilities,
                                  int EnableEncryption,
                                  uint8_t *OutBuf,
                                  size_t OutCap)
{
    static const uint16_t Dialects[5] = {
        SMB2_DIALECT_202,
        SMB2_DIALECT_210,
        SMB2_DIALECT_300,
        SMB2_DIALECT_302,
        SMB2_DIALECT_311
    };
    static const uint16_t Ciphers[3] = {
        SMB2_CIPHER_AES_256_GCM,
        SMB2_CIPHER_AES_128_GCM,
        SMB2_CIPHER_AES_128_CCM
    };
    size_t Pos;
    size_t CtxOffset;
    uint16_t CtxCount;
    size_t PreauthDataLen = 2U + 2U + 2U + 32U; /* HashAlgorithmCount + SaltLength + SHA512 + 32B salt */
    size_t EncDataLen = 2U + (3U * 2U);         /* CipherCount + 3 ciphers */
    size_t TotalLen;
    size_t i;

    if (!ClientGuid || !Salt || !OutBuf)
        return 0U;

    /* Header (64) + NegotiateRequest fixed body (36) + 5 dialects (10) = 110 -> aligned to 112 */
    CtxOffset = Align8(SMB2_HDR_SIZE + 36U + sizeof(Dialects));
    CtxCount = EnableEncryption ? 2U : 1U;
    TotalLen = CtxOffset + 8U + PreauthDataLen;
    if (EnableEncryption)
    {
        TotalLen = Align8(TotalLen);
        TotalLen += 8U + EncDataLen;
    }

    if (OutCap < TotalLen)
        return 0U;

    memset(OutBuf, 0, TotalLen);

    /* SMB2 Header */
    OutBuf[0] = 0xFEU;
    OutBuf[1] = 'S';
    OutBuf[2] = 'M';
    OutBuf[3] = 'B';
    PutLe16(OutBuf + 4U, SMB2_HDR_SIZE);
    PutLe16(OutBuf + 12U, SMB2_CMD_NEGOTIATE);
    PutLe16(OutBuf + 14U, 1U); /* CreditRequest */
    PutLe64(OutBuf + 24U, MessageId);

    /* SMB2 NEGOTIATE Request (MS-SMB2 2.2.3) */
    Pos = SMB2_HDR_SIZE;
    PutLe16(OutBuf + Pos, 36U); /* StructureSize */
    PutLe16(OutBuf + Pos + 2U, 5U); /* DialectCount */
    PutLe16(OutBuf + Pos + 4U, SecurityMode);
    PutLe32(OutBuf + Pos + 8U, Capabilities | (EnableEncryption ? SMB2_GLOBAL_CAP_ENCRYPTION : 0U));
    memcpy(OutBuf + Pos + 12U, ClientGuid, 16U);
    PutLe32(OutBuf + Pos + 28U, (uint32_t)CtxOffset);
    PutLe16(OutBuf + Pos + 32U, CtxCount);
    Pos += 36U;

    for (i = 0; i < 5U; ++i)
    {
        PutLe16(OutBuf + Pos, Dialects[i]);
        Pos += 2U;
    }

    Pos = CtxOffset;
    /* Context 1: SMB2_PREAUTH_INTEGRITY_CAPABILITIES */
    PutLe16(OutBuf + Pos, SMB2_CTX_PREAUTH_INTEGRITY);
    PutLe16(OutBuf + Pos + 2U, (uint16_t)PreauthDataLen);
    Pos += 8U;
    PutLe16(OutBuf + Pos, 1U);              /* HashAlgorithmCount */
    PutLe16(OutBuf + Pos + 2U, 32U);        /* SaltLength */
    PutLe16(OutBuf + Pos + 4U, SMB2_HASH_SHA512);
    memcpy(OutBuf + Pos + 6U, Salt, 32U);
    Pos += PreauthDataLen;

    if (EnableEncryption)
    {
        Pos = Align8(Pos);
        /* Context 2: SMB2_ENCRYPTION_CAPABILITIES */
        PutLe16(OutBuf + Pos, SMB2_CTX_ENCRYPTION_CAPS);
        PutLe16(OutBuf + Pos + 2U, (uint16_t)EncDataLen);
        Pos += 8U;
        PutLe16(OutBuf + Pos, 3U); /* CipherCount */
        Pos += 2U;
        for (i = 0; i < 3U; ++i)
        {
            PutLe16(OutBuf + Pos, Ciphers[i]);
            Pos += 2U;
        }
    }

    return TotalLen;
}

int Smb3ParseNegotiateResponse(const uint8_t *Packet,
                               size_t PacketLen,
                               SMB3_NEGOTIATE_RESULT *ResultOut)
{
    const uint8_t *Body;
    uint16_t StructSize;
    uint16_t CtxCount;
    uint32_t CtxOffset;
    uint16_t i;
    size_t Pos;

    if (!Packet || !ResultOut || PacketLen < SMB2_HDR_SIZE + 64U)
        return 0;

    if (Packet[0] != 0xFEU || Packet[1] != 'S' || Packet[2] != 'M' || Packet[3] != 'B')
        return 0;
    if (GetLe16(Packet + 4U) != SMB2_HDR_SIZE || GetLe16(Packet + 12U) != SMB2_CMD_NEGOTIATE)
        return 0;

    Body = Packet + SMB2_HDR_SIZE;
    StructSize = GetLe16(Body);
    if (StructSize != 65U)
        return 0;

    memset(ResultOut, 0, sizeof(*ResultOut));
    ResultOut->SecurityMode = GetLe16(Body + 2U);
    ResultOut->DialectRevision = GetLe16(Body + 4U);
    CtxCount = GetLe16(Body + 6U);
    memcpy(ResultOut->ServerGuid, Body + 8U, 16U);
    ResultOut->Capabilities = GetLe32(Body + 24U);
    ResultOut->MaxTransactSize = GetLe32(Body + 28U);
    ResultOut->MaxReadSize = GetLe32(Body + 32U);
    ResultOut->MaxWriteSize = GetLe32(Body + 36U);
    CtxOffset = GetLe32(Body + 60U);

    if (ResultOut->DialectRevision != SMB2_DIALECT_311)
        return 1;

    if (CtxCount == 0U || CtxOffset < SMB2_HDR_SIZE + 64U || (CtxOffset & 7U) != 0U || CtxOffset >= PacketLen)
        return 0;

    Pos = (size_t)CtxOffset;
    for (i = 0; i < CtxCount; ++i)
    {
        uint16_t CtxType;
        uint16_t DataLen;

        if (i > 0U)
        {
            Pos = Align8(Pos);
        }
        if (Pos > PacketLen || PacketLen - Pos < 8U)
            return 0;

        CtxType = GetLe16(Packet + Pos);
        DataLen = GetLe16(Packet + Pos + 2U);
        Pos += 8U;
        if (PacketLen - Pos < (size_t)DataLen)
            return 0;

        if (CtxType == SMB2_CTX_PREAUTH_INTEGRITY)
        {
            uint16_t HashCount;
            uint16_t SaltLen;

            if (DataLen < 6U)
                return 0;
            HashCount = GetLe16(Packet + Pos);
            SaltLen = GetLe16(Packet + Pos + 2U);
            if (HashCount != 1U || (size_t)DataLen < 4U + 2U + (size_t)SaltLen)
                return 0;
            ResultOut->PreauthHashAlg = GetLe16(Packet + Pos + 4U);
            ResultOut->HasPreauthContext = 1;
        }
        else if (CtxType == SMB2_CTX_ENCRYPTION_CAPS)
        {
            uint16_t CipherCount;

            if (DataLen < 4U)
                return 0;
            CipherCount = GetLe16(Packet + Pos);
            if (CipherCount != 1U || (size_t)DataLen < 2U + 2U)
                return 0;
            ResultOut->EncryptionCipher = GetLe16(Packet + Pos + 2U);
            ResultOut->HasEncryptionContext = 1;
        }

        Pos += (size_t)DataLen;
    }

    return ResultOut->HasPreauthContext ? 1 : 0;
}

size_t Smb3EncodeTransformHeader(const SMB3_TRANSFORM_HEADER *Hdr,
                                 uint8_t *OutBuf,
                                 size_t OutCap)
{
    if (!Hdr || !OutBuf || OutCap < SMB2_TRANSFORM_HDR_SIZE)
        return 0U;
    if (Hdr->Flags != SMB2_TRANSFORM_FLAG_ENCRYPTED || Hdr->OriginalMessageSize == 0U || Hdr->SessionId == 0U)
        return 0U;

    memset(OutBuf, 0, SMB2_TRANSFORM_HDR_SIZE);
    OutBuf[0] = 0xFDU;
    OutBuf[1] = 'S';
    OutBuf[2] = 'M';
    OutBuf[3] = 'B';
    memcpy(OutBuf + 4U, Hdr->Signature, 16U);
    memcpy(OutBuf + 20U, Hdr->Nonce, 16U);
    PutLe32(OutBuf + 36U, Hdr->OriginalMessageSize);
    PutLe16(OutBuf + 42U, Hdr->Flags);
    PutLe64(OutBuf + 44U, Hdr->SessionId);
    return SMB2_TRANSFORM_HDR_SIZE;
}

int Smb3ParseTransformHeader(const uint8_t *Packet,
                             size_t PacketLen,
                             SMB3_TRANSFORM_HEADER *HdrOut)
{
    uint32_t OrigSize;
    uint16_t Flags;
    uint64_t SessionId;

    if (!Packet || !HdrOut || PacketLen < SMB2_TRANSFORM_HDR_SIZE)
        return 0;
    if (Packet[0] != 0xFDU || Packet[1] != 'S' || Packet[2] != 'M' || Packet[3] != 'B')
        return 0;

    OrigSize = GetLe32(Packet + 36U);
    Flags = GetLe16(Packet + 42U);
    SessionId = GetLe64(Packet + 44U);
    if (Flags != SMB2_TRANSFORM_FLAG_ENCRYPTED || OrigSize == 0U || SessionId == 0U)
        return 0;
    if (PacketLen - SMB2_TRANSFORM_HDR_SIZE < (size_t)OrigSize)
        return 0;

    memcpy(HdrOut->Signature, Packet + 4U, 16U);
    memcpy(HdrOut->Nonce, Packet + 20U, 16U);
    HdrOut->OriginalMessageSize = OrigSize;
    HdrOut->Flags = Flags;
    HdrOut->SessionId = SessionId;
    return 1;
}

int Smb3NormalizeUncPath(const char *UncPath, SMB3_UNC_PARTS *PartsOut)
{
    const char *P;
    size_t Len;
    size_t OutPos = 0U;
    size_t SegStarts[32];
    size_t Depth = 0U;

    if (!UncPath || !PartsOut)
        return 0;

    memset(PartsOut, 0, sizeof(*PartsOut));
    if (!((UncPath[0] == '\\' && UncPath[1] == '\\') || (UncPath[0] == '/' && UncPath[1] == '/')))
        return 0;

    P = UncPath + 2U;
    /* Server component */
    Len = 0U;
    while (*P && *P != '\\' && *P != '/')
    {
        if (Len + 1U >= sizeof(PartsOut->Server))
            return 0;
        PartsOut->Server[Len++] = *P++;
    }
    if (Len == 0U || (*P != '\\' && *P != '/'))
        return 0;
    PartsOut->Server[Len] = '\0';

    while (*P == '\\' || *P == '/')
        P++;

    /* Share component */
    Len = 0U;
    while (*P && *P != '\\' && *P != '/')
    {
        if (Len + 1U >= sizeof(PartsOut->Share))
            return 0;
        PartsOut->Share[Len++] = *P++;
    }
    if (Len == 0U)
        return 0;
    PartsOut->Share[Len] = '\0';

    /* Relative path with '.' and '..' normalization without escaping share root */
    while (*P)
    {
        const char *SegStart;
        size_t SegLen;

        while (*P == '\\' || *P == '/')
            P++;
        if (!*P)
            break;

        SegStart = P;
        while (*P && *P != '\\' && *P != '/')
            P++;
        SegLen = (size_t)(P - SegStart);

        if (SegLen == 1U && SegStart[0] == '.')
            continue;
        if (SegLen == 2U && SegStart[0] == '.' && SegStart[1] == '.')
        {
            if (Depth == 0U)
                return 0; /* Reject traversal above share root */
            OutPos = SegStarts[--Depth];
            PartsOut->RelPath[OutPos] = '\0';
            continue;
        }
        if (Depth >= 32U)
            return 0;

        SegStarts[Depth++] = OutPos;
        if (OutPos > 0U)
        {
            if (OutPos + 1U >= sizeof(PartsOut->RelPath))
                return 0;
            PartsOut->RelPath[OutPos++] = '\\';
        }
        if (OutPos + SegLen >= sizeof(PartsOut->RelPath))
            return 0;
        memcpy(PartsOut->RelPath + OutPos, SegStart, SegLen);
        OutPos += SegLen;
        PartsOut->RelPath[OutPos] = '\0';
    }

    return 1;
}
