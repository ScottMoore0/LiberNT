/*
 * PROJECT:     LiberNT Multiple UNC Provider (mup.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room SMB 3.1.1 negotiate context, transform header, and UNC codec (MS-SMB2)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef LIBERNT_MUP_SMB3_CODEC_H
#define LIBERNT_MUP_SMB3_CODEC_H

#include <stdint.h>
#include <stddef.h>

#define SMB2_HDR_SIZE                       64U
#define SMB2_CMD_NEGOTIATE                  0x0000U

#define SMB2_DIALECT_202                    0x0202U
#define SMB2_DIALECT_210                    0x0210U
#define SMB2_DIALECT_300                    0x0300U
#define SMB2_DIALECT_302                    0x0302U
#define SMB2_DIALECT_311                    0x0311U

#define SMB2_NEGOTIATE_SIGNING_ENABLED      0x0001U
#define SMB2_NEGOTIATE_SIGNING_REQUIRED     0x0002U

#define SMB2_GLOBAL_CAP_DFS                 0x00000001U
#define SMB2_GLOBAL_CAP_LEASING             0x00000002U
#define SMB2_GLOBAL_CAP_LARGE_MTU           0x00000004U
#define SMB2_GLOBAL_CAP_MULTI_CHANNEL       0x00000008U
#define SMB2_GLOBAL_CAP_ENCRYPTION          0x00000040U

#define SMB2_CTX_PREAUTH_INTEGRITY          0x0001U
#define SMB2_CTX_ENCRYPTION_CAPS            0x0002U

#define SMB2_HASH_SHA512                    0x0001U

#define SMB2_CIPHER_NONE                    0x0000U
#define SMB2_CIPHER_AES_128_CCM             0x0001U
#define SMB2_CIPHER_AES_128_GCM             0x0002U
#define SMB2_CIPHER_AES_256_CCM             0x0003U
#define SMB2_CIPHER_AES_256_GCM             0x0004U

#define SMB2_TRANSFORM_HDR_SIZE             52U
#define SMB2_TRANSFORM_FLAG_ENCRYPTED       0x0001U

typedef struct _SMB3_NEGOTIATE_RESULT
{
    uint16_t DialectRevision;
    uint16_t SecurityMode;
    uint32_t Capabilities;
    uint32_t MaxTransactSize;
    uint32_t MaxReadSize;
    uint32_t MaxWriteSize;
    uint16_t PreauthHashAlg;
    uint16_t EncryptionCipher;
    uint8_t  ServerGuid[16];
    int      HasPreauthContext;
    int      HasEncryptionContext;
} SMB3_NEGOTIATE_RESULT;

typedef struct _SMB3_TRANSFORM_HEADER
{
    uint8_t  Signature[16];
    uint8_t  Nonce[16];
    uint32_t OriginalMessageSize;
    uint16_t Flags;
    uint64_t SessionId;
} SMB3_TRANSFORM_HEADER;

typedef struct _SMB3_UNC_PARTS
{
    char Server[64];
    char Share[64];
    char RelPath[256];
} SMB3_UNC_PARTS;

size_t Smb3EncodeNegotiateRequest(uint64_t MessageId,
                                  const uint8_t ClientGuid[16],
                                  const uint8_t Salt[32],
                                  uint16_t SecurityMode,
                                  uint32_t Capabilities,
                                  int EnableEncryption,
                                  uint8_t *OutBuf,
                                  size_t OutCap);

int Smb3ParseNegotiateResponse(const uint8_t *Packet,
                               size_t PacketLen,
                               SMB3_NEGOTIATE_RESULT *ResultOut);

size_t Smb3EncodeTransformHeader(const SMB3_TRANSFORM_HEADER *Hdr,
                                 uint8_t *OutBuf,
                                 size_t OutCap);

int Smb3ParseTransformHeader(const uint8_t *Packet,
                             size_t PacketLen,
                             SMB3_TRANSFORM_HEADER *HdrOut);

int Smb3NormalizeUncPath(const char *UncPath, SMB3_UNC_PARTS *PartsOut);

#endif /* LIBERNT_MUP_SMB3_CODEC_H */
