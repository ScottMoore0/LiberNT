/*
 * PROJECT:     LiberNT New Cryptographic Library (ncrypt.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     TPM 2.0 measured boot PCR extend/quote/unseal policy and virtual FIDO2/WebAuthn verifier
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "tpm2_policy_fido2.h"
#include "tpm2_ksp.h"

static const uint32_t Sha256K[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

typedef struct _SHA256_CTX
{
    uint32_t State[8];
    uint64_t BitLen;
    uint8_t  Buf[64];
    size_t   BufLen;
} SHA256_CTX;

static uint32_t Rotr32(uint32_t x, uint32_t n)
{
    return (x >> n) | (x << (32U - n));
}

static void PutBe16Local(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFU);
}

static void PutBe32Local(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static uint32_t GetBe32Local(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) |
           ((uint32_t)p[3]);
}

static int CtEqual(const uint8_t *A, const uint8_t *B, size_t Len)
{
    size_t i;
    uint8_t Diff = 0U;
    for (i = 0; i < Len; ++i)
        Diff |= (uint8_t)(A[i] ^ B[i]);
    return Diff == 0U;
}

static void Sha256Transform(SHA256_CTX *Ctx, const uint8_t Block[64])
{
    uint32_t W[64];
    uint32_t a, b, c, d, e, f, g, h;
    uint32_t i;

    for (i = 0; i < 16U; ++i)
        W[i] = GetBe32Local(Block + i * 4U);
    for (i = 16U; i < 64U; ++i)
    {
        uint32_t s0 = Rotr32(W[i - 15U], 7U) ^ Rotr32(W[i - 15U], 18U) ^ (W[i - 15U] >> 3U);
        uint32_t s1 = Rotr32(W[i - 2U], 17U) ^ Rotr32(W[i - 2U], 19U) ^ (W[i - 2U] >> 10U);
        W[i] = W[i - 16U] + s0 + W[i - 7U] + s1;
    }

    a = Ctx->State[0]; b = Ctx->State[1]; c = Ctx->State[2]; d = Ctx->State[3];
    e = Ctx->State[4]; f = Ctx->State[5]; g = Ctx->State[6]; h = Ctx->State[7];

    for (i = 0; i < 64U; ++i)
    {
        uint32_t S1 = Rotr32(e, 6U) ^ Rotr32(e, 11U) ^ Rotr32(e, 25U);
        uint32_t Ch = (e & f) ^ ((~e) & g);
        uint32_t Temp1 = h + S1 + Ch + Sha256K[i] + W[i];
        uint32_t S0 = Rotr32(a, 2U) ^ Rotr32(a, 13U) ^ Rotr32(a, 22U);
        uint32_t Maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t Temp2 = S0 + Maj;

        h = g; g = f; f = e; e = d + Temp1;
        d = c; c = b; b = a; a = Temp1 + Temp2;
    }

    Ctx->State[0] += a; Ctx->State[1] += b; Ctx->State[2] += c; Ctx->State[3] += d;
    Ctx->State[4] += e; Ctx->State[5] += f; Ctx->State[6] += g; Ctx->State[7] += h;
}

static void Sha256Init(SHA256_CTX *Ctx)
{
    Ctx->State[0] = 0x6a09e667U; Ctx->State[1] = 0xbb67ae85U;
    Ctx->State[2] = 0x3c6ef372U; Ctx->State[3] = 0xa54ff53aU;
    Ctx->State[4] = 0x510e527fU; Ctx->State[5] = 0x9b05688cU;
    Ctx->State[6] = 0x1f83d9abU; Ctx->State[7] = 0x5be0cd19U;
    Ctx->BitLen = 0ULL;
    Ctx->BufLen = 0U;
}

static void Sha256Update(SHA256_CTX *Ctx, const uint8_t *Data, size_t Len)
{
    size_t i;
    for (i = 0; i < Len; ++i)
    {
        Ctx->Buf[Ctx->BufLen++] = Data[i];
        if (Ctx->BufLen == 64U)
        {
            Sha256Transform(Ctx, Ctx->Buf);
            Ctx->BitLen += 512ULL;
            Ctx->BufLen = 0U;
        }
    }
}

static void Sha256Final(SHA256_CTX *Ctx, uint8_t Out[32])
{
    uint32_t i;
    uint64_t TotalBits = Ctx->BitLen + ((uint64_t)Ctx->BufLen * 8ULL);

    Ctx->Buf[Ctx->BufLen++] = 0x80U;
    if (Ctx->BufLen > 56U)
    {
        while (Ctx->BufLen < 64U)
            Ctx->Buf[Ctx->BufLen++] = 0U;
        Sha256Transform(Ctx, Ctx->Buf);
        Ctx->BufLen = 0U;
    }
    while (Ctx->BufLen < 56U)
        Ctx->Buf[Ctx->BufLen++] = 0U;

    PutBe32Local(Ctx->Buf + 56U, (uint32_t)(TotalBits >> 32));
    PutBe32Local(Ctx->Buf + 60U, (uint32_t)(TotalBits & 0xFFFFFFFFULL));
    Sha256Transform(Ctx, Ctx->Buf);

    for (i = 0; i < 8U; ++i)
        PutBe32Local(Out + i * 4U, Ctx->State[i]);
}

void Tpm2Sha256(const uint8_t *Data, size_t Len, uint8_t Out[32])
{
    SHA256_CTX Ctx;
    if (!Out)
        return;
    Sha256Init(&Ctx);
    if (Data && Len > 0U)
        Sha256Update(&Ctx, Data, Len);
    Sha256Final(&Ctx, Out);
}

void Tpm2HmacSha256(const uint8_t *Key, size_t KeyLen,
                    const uint8_t *Data, size_t DataLen,
                    uint8_t Out[32])
{
    uint8_t KBlock[64];
    uint8_t Pad[64];
    uint8_t Inner[32];
    SHA256_CTX Ctx;
    size_t i;

    if (!Out)
        return;
    memset(KBlock, 0, sizeof(KBlock));
    if (Key && KeyLen > 0U)
    {
        if (KeyLen > 64U)
            Tpm2Sha256(Key, KeyLen, KBlock);
        else
            memcpy(KBlock, Key, KeyLen);
    }

    for (i = 0; i < 64U; ++i)
        Pad[i] = (uint8_t)(KBlock[i] ^ 0x36U);
    Sha256Init(&Ctx);
    Sha256Update(&Ctx, Pad, 64U);
    if (Data && DataLen > 0U)
        Sha256Update(&Ctx, Data, DataLen);
    Sha256Final(&Ctx, Inner);

    for (i = 0; i < 64U; ++i)
        Pad[i] = (uint8_t)(KBlock[i] ^ 0x5CU);
    Sha256Init(&Ctx);
    Sha256Update(&Ctx, Pad, 64U);
    Sha256Update(&Ctx, Inner, 32U);
    Sha256Final(&Ctx, Out);
}

void Tpm2BankInit(TPM2_MEASURED_BANK *Bank)
{
    if (!Bank)
        return;
    memset(Bank, 0, sizeof(*Bank));
}

int Tpm2PcrExtend(TPM2_MEASURED_BANK *Bank, uint32_t PcrIndex, const uint8_t Digest[32])
{
    uint8_t Combined[64];

    if (!Bank || !Digest || PcrIndex >= TPM2_PCR_COUNT)
        return 0;

    memcpy(Combined, Bank->Pcr[PcrIndex], 32U);
    memcpy(Combined + 32U, Digest, 32U);
    Tpm2Sha256(Combined, sizeof(Combined), Bank->Pcr[PcrIndex]);
    Bank->ExtendCount++;
    return 1;
}

int Tpm2ComputePcrPolicyDigest(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask, uint8_t PolicyOut[32])
{
    SHA256_CTX Ctx;
    uint8_t MaskBe[4];
    uint32_t i;

    if (!Bank || !PolicyOut || (PcrMask & 0x00FFFFFFU) == 0U || (PcrMask & ~0x00FFFFFFU) != 0U)
        return 0;

    Sha256Init(&Ctx);
    PutBe32Local(MaskBe, PcrMask);
    Sha256Update(&Ctx, MaskBe, 4U);
    for (i = 0; i < TPM2_PCR_COUNT; ++i)
    {
        if (PcrMask & (1U << i))
            Sha256Update(&Ctx, Bank->Pcr[i], 32U);
    }
    Sha256Final(&Ctx, PolicyOut);
    return 1;
}

size_t Tpm2BuildPcrExtendSha256(uint8_t *Buffer, size_t Capacity,
                                uint32_t PcrIndex, const uint8_t Digest[32])
{
    const size_t Total = 65U;

    if (!Buffer || !Digest || Capacity < Total || PcrIndex >= TPM2_PCR_COUNT)
        return 0;

    memset(Buffer, 0, Total);
    PutBe16Local(Buffer + 0U, TPM2_ST_SESSIONS);
    PutBe32Local(Buffer + 2U, (uint32_t)Total);
    PutBe32Local(Buffer + 6U, TPM2_CC_PCR_EXTEND);
    PutBe32Local(Buffer + 10U, PcrIndex);
    PutBe32Local(Buffer + 14U, 9U);
    PutBe32Local(Buffer + 18U, TPM2_RS_PW);
    PutBe16Local(Buffer + 22U, 0U);
    Buffer[24U] = 0U;
    PutBe16Local(Buffer + 25U, 0U);
    PutBe32Local(Buffer + 27U, 1U);
    PutBe16Local(Buffer + 31U, TPM2_ALG_SHA256);
    memcpy(Buffer + 33U, Digest, 32U);
    return Total;
}

size_t Tpm2BuildQuoteSha256(uint8_t *Buffer, size_t Capacity,
                            uint32_t SignHandle, const uint8_t *Nonce, uint16_t NonceLen,
                            uint32_t PcrMask)
{
    size_t Total = 10U + 4U + 4U + 9U + 2U + (size_t)NonceLen + 2U + 10U;
    size_t Pos = 0;

    if (!Buffer || Capacity < Total || (NonceLen > 0U && !Nonce) || (PcrMask & 0x00FFFFFFU) == 0U)
        return 0;

    PutBe16Local(Buffer + Pos, TPM2_ST_SESSIONS); Pos += 2U;
    PutBe32Local(Buffer + Pos, (uint32_t)Total);  Pos += 4U;
    PutBe32Local(Buffer + Pos, TPM2_CC_QUOTE);    Pos += 4U;
    PutBe32Local(Buffer + Pos, SignHandle);       Pos += 4U;
    PutBe32Local(Buffer + Pos, 9U);               Pos += 4U;
    PutBe32Local(Buffer + Pos, TPM2_RS_PW);       Pos += 4U;
    PutBe16Local(Buffer + Pos, 0U);               Pos += 2U;
    Buffer[Pos++] = 0U;
    PutBe16Local(Buffer + Pos, 0U);               Pos += 2U;
    PutBe16Local(Buffer + Pos, NonceLen);         Pos += 2U;
    if (NonceLen > 0U)
    {
        memcpy(Buffer + Pos, Nonce, NonceLen);
        Pos += NonceLen;
    }
    PutBe16Local(Buffer + Pos, TPM2_ALG_NULL);    Pos += 2U;
    PutBe32Local(Buffer + Pos, 1U);               Pos += 4U;
    PutBe16Local(Buffer + Pos, TPM2_ALG_SHA256);  Pos += 2U;
    Buffer[Pos++] = 3U;
    Buffer[Pos++] = (uint8_t)(PcrMask & 0xFFU);
    Buffer[Pos++] = (uint8_t)((PcrMask >> 8) & 0xFFU);
    Buffer[Pos++] = (uint8_t)((PcrMask >> 16) & 0xFFU);
    return Pos;
}

static void ComputeQuoteMac(const TPM2_PCR_QUOTE *Quote, const uint8_t AkKey[32], uint8_t TagOut[32])
{
    uint8_t Msg[4U + 32U + 32U];
    PutBe32Local(Msg, Quote->PcrMask);
    memcpy(Msg + 4U, Quote->Nonce, 32U);
    memcpy(Msg + 36U, Quote->PolicyDigest, 32U);
    Tpm2HmacSha256(AkKey, 32U, Msg, sizeof(Msg), TagOut);
}

int Tpm2GenerateQuote(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask,
                      const uint8_t Nonce[32], const uint8_t AkKey[32],
                      TPM2_PCR_QUOTE *QuoteOut)
{
    if (!Bank || !Nonce || !AkKey || !QuoteOut)
        return 0;

    memset(QuoteOut, 0, sizeof(*QuoteOut));
    QuoteOut->PcrMask = PcrMask;
    memcpy(QuoteOut->Nonce, Nonce, 32U);
    if (!Tpm2ComputePcrPolicyDigest(Bank, PcrMask, QuoteOut->PolicyDigest))
        return 0;

    ComputeQuoteMac(QuoteOut, AkKey, QuoteOut->Signature);
    return 1;
}

int Tpm2VerifyQuote(const TPM2_MEASURED_BANK *Bank, const TPM2_PCR_QUOTE *Quote,
                    const uint8_t ExpectedNonce[32], const uint8_t AkKey[32])
{
    uint8_t CurPolicy[32];
    uint8_t ExpectedSig[32];

    if (!Bank || !Quote || !ExpectedNonce || !AkKey)
        return 0;
    if (!CtEqual(Quote->Nonce, ExpectedNonce, 32U))
        return 0;
    if (!Tpm2ComputePcrPolicyDigest(Bank, Quote->PcrMask, CurPolicy))
        return 0;
    if (!CtEqual(Quote->PolicyDigest, CurPolicy, 32U))
        return 0;

    ComputeQuoteMac(Quote, AkKey, ExpectedSig);
    return CtEqual(Quote->Signature, ExpectedSig, 32U);
}

static void DeriveMaskBlock(const uint8_t StorageKey[32], const uint8_t Policy[32],
                            uint32_t Counter, uint8_t Out[32])
{
    uint8_t Input[36];
    memcpy(Input, Policy, 32U);
    PutBe32Local(Input + 32U, Counter);
    Tpm2HmacSha256(StorageKey, 32U, Input, sizeof(Input), Out);
}

static void ComputeSealTag(const uint8_t StorageKey[32], const TPM2_SEALED_BLOB *Blob, uint8_t TagOut[32])
{
    uint8_t Msg[4U + 32U + 4U + TPM2_MAX_SEALED_SECRET];
    size_t Len = 4U + 32U + 4U + Blob->SecretLen;

    PutBe32Local(Msg, Blob->PcrMask);
    memcpy(Msg + 4U, Blob->ExpectedPolicy, 32U);
    PutBe32Local(Msg + 36U, Blob->SecretLen);
    memcpy(Msg + 40U, Blob->Ciphertext, Blob->SecretLen);
    Tpm2HmacSha256(StorageKey, 32U, Msg, Len, TagOut);
}

int Tpm2SealSecretWithPcrPolicy(const TPM2_MEASURED_BANK *Bank, uint32_t PcrMask,
                                const uint8_t StorageKey[32],
                                const uint8_t *Secret, size_t SecretLen,
                                TPM2_SEALED_BLOB *BlobOut)
{
    size_t i;
    uint8_t Stream[32];

    if (!Bank || !StorageKey || !Secret || !BlobOut || SecretLen == 0U || SecretLen > TPM2_MAX_SEALED_SECRET)
        return 0;

    memset(BlobOut, 0, sizeof(*BlobOut));
    BlobOut->PcrMask = PcrMask;
    if (!Tpm2ComputePcrPolicyDigest(Bank, PcrMask, BlobOut->ExpectedPolicy))
        return 0;

    BlobOut->SecretLen = (uint32_t)SecretLen;
    for (i = 0; i < SecretLen; ++i)
    {
        if ((i & 31U) == 0U)
            DeriveMaskBlock(StorageKey, BlobOut->ExpectedPolicy, (uint32_t)(i >> 5), Stream);
        BlobOut->Ciphertext[i] = (uint8_t)(Secret[i] ^ Stream[i & 31U]);
    }
    ComputeSealTag(StorageKey, BlobOut, BlobOut->AuthTag);
    BlobOut->Valid = 1U;
    return 1;
}

int Tpm2UnsealSecretWithPcrPolicy(const TPM2_MEASURED_BANK *Bank,
                                  const uint8_t StorageKey[32],
                                  const TPM2_SEALED_BLOB *Blob,
                                  uint8_t *SecretOut, size_t SecretCap,
                                  size_t *SecretLenOut)
{
    uint8_t CurPolicy[32];
    uint8_t ExpectedTag[32];
    uint8_t Stream[32];
    size_t i;

    if (SecretLenOut)
        *SecretLenOut = 0U;
    if (SecretOut && SecretCap > 0U)
        memset(SecretOut, 0, SecretCap);

    if (!Bank || !StorageKey || !Blob || !Blob->Valid || !SecretOut || !SecretLenOut)
        return 0;
    if (Blob->SecretLen == 0U || Blob->SecretLen > TPM2_MAX_SEALED_SECRET || Blob->SecretLen > SecretCap)
        return 0;

    if (!Tpm2ComputePcrPolicyDigest(Bank, Blob->PcrMask, CurPolicy))
        return 0;
    if (!CtEqual(CurPolicy, Blob->ExpectedPolicy, 32U))
        return 0;

    ComputeSealTag(StorageKey, Blob, ExpectedTag);
    if (!CtEqual(ExpectedTag, Blob->AuthTag, 32U))
        return 0;

    for (i = 0; i < Blob->SecretLen; ++i)
    {
        if ((i & 31U) == 0U)
            DeriveMaskBlock(StorageKey, CurPolicy, (uint32_t)(i >> 5), Stream);
        SecretOut[i] = (uint8_t)(Blob->Ciphertext[i] ^ Stream[i & 31U]);
    }
    *SecretLenOut = Blob->SecretLen;
    return 1;
}

int Fido2RegisterCredential(FIDO2_CREDENTIAL *Cred, const char *RpId, const uint8_t SecretKey[32])
{
    size_t RpLen;
    if (!Cred || !RpId || !SecretKey)
        return 0;
    RpLen = strlen(RpId);
    if (RpLen == 0U)
        return 0;

    memset(Cred, 0, sizeof(*Cred));
    Tpm2Sha256((const uint8_t *)RpId, RpLen, Cred->RpIdHash);
    memcpy(Cred->SecretKey, SecretKey, 32U);
    Cred->SignCount = 0U;
    Cred->Active = 1U;
    return 1;
}

int Fido2BuildAssertion(const FIDO2_CREDENTIAL *Cred,
                        uint8_t Flags,
                        uint32_t SignCount,
                        const uint8_t *ClientDataJson,
                        size_t ClientDataLen,
                        uint8_t *AuthDataOut,
                        size_t AuthDataCap,
                        uint8_t SigOut[32])
{
    uint8_t ClientHash[32];
    uint8_t SignedPayload[FIDO2_AUTH_DATA_MIN_LEN + 32U];

    if (!Cred || !Cred->Active || !ClientDataJson || ClientDataLen == 0U ||
        !AuthDataOut || AuthDataCap < FIDO2_AUTH_DATA_MIN_LEN || !SigOut)
    {
        return 0;
    }

    memcpy(AuthDataOut, Cred->RpIdHash, 32U);
    AuthDataOut[32U] = Flags;
    PutBe32Local(AuthDataOut + 33U, SignCount);

    Tpm2Sha256(ClientDataJson, ClientDataLen, ClientHash);
    memcpy(SignedPayload, AuthDataOut, FIDO2_AUTH_DATA_MIN_LEN);
    memcpy(SignedPayload + FIDO2_AUTH_DATA_MIN_LEN, ClientHash, 32U);
    Tpm2HmacSha256(Cred->SecretKey, 32U, SignedPayload, sizeof(SignedPayload), SigOut);
    return 1;
}

int Fido2VerifyAssertion(FIDO2_CREDENTIAL *Cred,
                         const char *ExpectedRpId,
                         int RequireUserVerification,
                         const uint8_t *AuthData,
                         size_t AuthDataLen,
                         const uint8_t *ClientDataJson,
                         size_t ClientDataLen,
                         const uint8_t Sig[32])
{
    uint8_t ExpectedRpHash[32];
    uint8_t ClientHash[32];
    uint8_t ExpectedSig[32];
    uint8_t SignedPayload[256U + 32U];
    uint8_t Flags;
    uint32_t NewSignCount;
    size_t RpLen;

    if (!Cred || !Cred->Active || !ExpectedRpId || !AuthData || !ClientDataJson || !Sig)
        return 0;
    RpLen = strlen(ExpectedRpId);
    if (RpLen == 0U || AuthDataLen < FIDO2_AUTH_DATA_MIN_LEN || AuthDataLen > 256U || ClientDataLen == 0U)
        return 0;

    Tpm2Sha256((const uint8_t *)ExpectedRpId, RpLen, ExpectedRpHash);
    if (!CtEqual(ExpectedRpHash, Cred->RpIdHash, 32U))
        return 0;
    if (!CtEqual(AuthData, ExpectedRpHash, 32U))
        return 0;

    Flags = AuthData[32U];
    if ((Flags & FIDO2_FLAG_UP) == 0U)
        return 0;
    if (RequireUserVerification && (Flags & FIDO2_FLAG_UV) == 0U)
        return 0;

    NewSignCount = GetBe32Local(AuthData + 33U);
    if (NewSignCount <= Cred->SignCount)
        return 0;

    Tpm2Sha256(ClientDataJson, ClientDataLen, ClientHash);
    memcpy(SignedPayload, AuthData, AuthDataLen);
    memcpy(SignedPayload + AuthDataLen, ClientHash, 32U);
    Tpm2HmacSha256(Cred->SecretKey, 32U, SignedPayload, AuthDataLen + 32U, ExpectedSig);
    if (!CtEqual(Sig, ExpectedSig, 32U))
        return 0;

    Cred->SignCount = NewSignCount;
    return 1;
}
