/*
 * PROJECT:     LiberNT Multiple UNC Provider (mup.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     SMB 3.1.1 SHA-512 preauth hash chain, SP800-108 KDF, and AES-128-GCM transform crypto
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_MUP_SMB3_CRYPTO_H
#define LIBERNT_MUP_SMB3_CRYPTO_H

#include <stdint.h>
#include <stddef.h>
#include "smb3_codec.h"

#define SMB3_PREAUTH_HASH_SIZE  64U
#define SMB3_AES128_KEY_SIZE    16U
#define SMB3_GCM_NONCE_SIZE     12U
#define SMB3_GCM_TAG_SIZE       16U

typedef struct _SMB3_SESSION_KEYS
{
    uint8_t PreauthHash[SMB3_PREAUTH_HASH_SIZE];
    uint8_t SigningKey[SMB3_AES128_KEY_SIZE];
    uint8_t EncryptionKey[SMB3_AES128_KEY_SIZE];
    uint8_t DecryptionKey[SMB3_AES128_KEY_SIZE];
} SMB3_SESSION_KEYS;

void Smb3Sha512(const uint8_t *Data, size_t Len, uint8_t Out[64]);
void Smb3PreauthHashInit(uint8_t Hash[64]);
void Smb3PreauthHashUpdate(uint8_t Hash[64], const uint8_t *Msg, size_t MsgLen);

void Smb3HmacSha256(const uint8_t *Key, size_t KeyLen,
                    const uint8_t *Data, size_t DataLen,
                    uint8_t Out[32]);

int Smb3KdfSp800108(const uint8_t *SessionKey, size_t SessionKeyLen,
                    const char *LabelWithNul, size_t LabelLen,
                    const uint8_t *Context, size_t ContextLen,
                    uint8_t *OutKey, size_t OutKeyLen);

int Smb3DeriveSessionKeys311(const uint8_t SessionKey[16],
                             const uint8_t PreauthHash[64],
                             SMB3_SESSION_KEYS *KeysOut);

void Smb3Aes128GcmSeal(const uint8_t Key[16],
                       const uint8_t Nonce[12],
                       const uint8_t *Aad, size_t AadLen,
                       const uint8_t *Plain, size_t PlainLen,
                       uint8_t *CipherOut,
                       uint8_t TagOut[16]);

int Smb3Aes128GcmOpen(const uint8_t Key[16],
                      const uint8_t Nonce[12],
                      const uint8_t *Aad, size_t AadLen,
                      const uint8_t *Cipher, size_t CipherLen,
                      const uint8_t Tag[16],
                      uint8_t *PlainOut);

size_t Smb3EncryptTransformMessage(const uint8_t EncKey[16],
                                   uint64_t SessionId,
                                   const uint8_t Nonce12[12],
                                   const uint8_t *PlainSmb2,
                                   size_t PlainLen,
                                   uint8_t *OutBuf,
                                   size_t OutCap);

size_t Smb3DecryptTransformMessage(const uint8_t DecKey[16],
                                   uint64_t ExpectedSessionId,
                                   const uint8_t *TransformMsg,
                                   size_t TransformLen,
                                   uint8_t *OutPlain,
                                   size_t OutCap);

#endif /* LIBERNT_MUP_SMB3_CRYPTO_H */
