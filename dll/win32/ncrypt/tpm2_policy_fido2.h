/*
 * PROJECT:     LiberNT New Cryptographic Library (ncrypt.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     TPM 2.0 measured boot PCR extend/quote/unseal policy and virtual FIDO2/WebAuthn verifier
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _NCRYPT_TPM2_POLICY_FIDO2_H_
#define _NCRYPT_TPM2_POLICY_FIDO2_H_

#include <stdint.h>
#include <stddef.h>

#define TPM2_CC_PCR_EXTEND          0x00000182U
#define TPM2_CC_QUOTE               0x00000158U
#define TPM2_PCR_COUNT              24U
#define TPM2_SHA256_SIZE            32U
#define TPM2_MAX_SEALED_SECRET      128U

#define FIDO2_AUTH_DATA_MIN_LEN     37U
#define FIDO2_FLAG_UP               0x01U
#define FIDO2_FLAG_UV               0x04U

typedef struct _TPM2_MEASURED_BANK
{
    uint32_t ExtendCount;
    uint8_t  Pcr[TPM2_PCR_COUNT][TPM2_SHA256_SIZE];
} TPM2_MEASURED_BANK;

typedef struct _TPM2_PCR_QUOTE
{
    uint32_t PcrMask;
    uint8_t  Nonce[32];
    uint8_t  PolicyDigest[32];
    uint8_t  Signature[32];
} TPM2_PCR_QUOTE;

typedef struct _TPM2_SEALED_BLOB
{
    uint32_t Valid;
    uint32_t PcrMask;
    uint8_t  ExpectedPolicy[32];
    uint32_t SecretLen;
    uint8_t  Ciphertext[TPM2_MAX_SEALED_SECRET];
    uint8_t  AuthTag[32];
} TPM2_SEALED_BLOB;

typedef struct _FIDO2_CREDENTIAL
{
    uint32_t Active;
    uint32_t SignCount;
    uint8_t  RpIdHash[32];
    uint8_t  SecretKey[32];
} FIDO2_CREDENTIAL;

void Tpm2Sha256(const uint8_t *Data, size_t Len, uint8_t Out[32]);
void Tpm2HmacSha256(const uint8_t *Key, size_t KeyLen,
                    const uint8_t *Data, size_t DataLen,
                    uint8_t Out[32]);

void Tpm2BankInit(TPM2_MEASURED_BANK *Bank);
int Tpm2PcrExtend(TPM2_MEASURED_BANK *Bank, uint32_t PcrIndex, const uint8_t Digest[32]);
int Tpm2ComputePcrPolicyDigest(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask, uint8_t PolicyOut[32]);

size_t Tpm2BuildPcrExtendSha256(uint8_t *Buffer, size_t Capacity,
                                uint32_t PcrIndex, const uint8_t Digest[32]);
size_t Tpm2BuildQuoteSha256(uint8_t *Buffer, size_t Capacity,
                            uint32_t SignHandle, const uint8_t *Nonce, uint16_t NonceLen,
                            uint32_t PcrMask);

int Tpm2GenerateQuote(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask,
                      const uint8_t Nonce[32], const uint8_t AkKey[32],
                      TPM2_PCR_QUOTE *QuoteOut);
int Tpm2VerifyQuote(const TPM2_MEASURED_BANK *Bank, const TPM2_PCR_QUOTE *Quote,
                    const uint8_t ExpectedNonce[32], const uint8_t AkKey[32]);

int Tpm2SealSecretWithPcrPolicy(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask,
                                const uint8_t StorageKey[32],
                                const uint8_t *Secret, size_t SecretLen,
                                TPM2_SEALED_BLOB *BlobOut);
int Tpm2UnsealSecretWithPcrPolicy(const TPM2_MEASURED_BANK *Bank,
                                  const uint8_t StorageKey[32],
                                  const TPM2_SEALED_BLOB *Blob,
                                  uint8_t *SecretOut, size_t SecretCap,
                                  size_t *SecretLenOut);

int Fido2RegisterCredential(FIDO2_CREDENTIAL *Cred, const char *RpId, const uint8_t SecretKey[32]);
int Fido2BuildAssertion(const FIDO2_CREDENTIAL *Cred,
                        uint8_t Flags,
                        uint32_t SignCount,
                        const uint8_t *ClientDataJson,
                        size_t ClientDataLen,
                        uint8_t *AuthDataOut,
                        size_t AuthDataCap,
                        uint8_t SigOut[32]);
int Fido2VerifyAssertion(FIDO2_CREDENTIAL *Cred,
                         const char *ExpectedRpId,
                         int RequireUserVerification,
                         const uint8_t *AuthData,
                         size_t AuthDataLen,
                         const uint8_t *ClientDataJson,
                         size_t ClientDataLen,
                         const uint8_t Sig[32]);

#endif /* _NCRYPT_TPM2_POLICY_FIDO2_H_ */
