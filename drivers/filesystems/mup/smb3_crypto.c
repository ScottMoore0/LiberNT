/*
 * PROJECT:     LiberNT Multiple UNC Provider (mup.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     SMB 3.1.1 SHA-512 preauth hash chain, SP800-108 KDF, and AES-128-GCM transform crypto
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "smb3_crypto.h"

static uint32_t SmbLoadBe32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t SmbLoadBe64(const uint8_t *p)
{
    return ((uint64_t)SmbLoadBe32(p) << 32) | (uint64_t)SmbLoadBe32(p + 4U);
}

static void SmbStoreBe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void SmbStoreBe64(uint8_t *p, uint64_t v)
{
    SmbStoreBe32(p, (uint32_t)(v >> 32));
    SmbStoreBe32(p + 4U, (uint32_t)(v & 0xFFFFFFFFULL));
}

static uint32_t SmbRotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32U - n)); }
static uint64_t SmbRotr64(uint64_t x, uint32_t n) { return (x >> n) | (x << (64U - n)); }

static const uint32_t Sha256K[64] = {
    0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
    0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
    0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
    0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
    0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
    0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
    0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
    0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
};

typedef struct _SMB_SHA256_CTX
{
    uint32_t State[8];
    uint64_t BitLen;
    uint8_t  Buf[64];
    size_t   BufLen;
} SMB_SHA256_CTX;

static void Sha256Transform(uint32_t State[8], const uint8_t Block[64])
{
    uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
    size_t i;

    for (i = 0; i < 16U; ++i) w[i] = SmbLoadBe32(Block + i * 4U);
    for (i = 16U; i < 64U; ++i)
    {
        uint32_t s0 = SmbRotr32(w[i - 15U], 7U) ^ SmbRotr32(w[i - 15U], 18U) ^ (w[i - 15U] >> 3);
        uint32_t s1 = SmbRotr32(w[i - 2U], 17U) ^ SmbRotr32(w[i - 2U], 19U) ^ (w[i - 2U] >> 10);
        w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
    }
    a = State[0]; b = State[1]; c = State[2]; d = State[3];
    e = State[4]; f = State[5]; g = State[6]; h = State[7];
    for (i = 0; i < 64U; ++i)
    {
        uint32_t S1 = SmbRotr32(e, 6U) ^ SmbRotr32(e, 11U) ^ SmbRotr32(e, 25U);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t S0 = SmbRotr32(a, 2U) ^ SmbRotr32(a, 13U) ^ SmbRotr32(a, 22U);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        t1 = h + S1 + ch + Sha256K[i] + w[i];
        t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    State[0] += a; State[1] += b; State[2] += c; State[3] += d;
    State[4] += e; State[5] += f; State[6] += g; State[7] += h;
}

static void Sha256Init(SMB_SHA256_CTX *Ctx)
{
    Ctx->State[0] = 0x6a09e667U; Ctx->State[1] = 0xbb67ae85U;
    Ctx->State[2] = 0x3c6ef372U; Ctx->State[3] = 0xa54ff53aU;
    Ctx->State[4] = 0x510e527fU; Ctx->State[5] = 0x9b05688cU;
    Ctx->State[6] = 0x1f83d9abU; Ctx->State[7] = 0x5be0cd19U;
    Ctx->BitLen = 0ULL;
    Ctx->BufLen = 0U;
}

static void Sha256Update(SMB_SHA256_CTX *Ctx, const uint8_t *Data, size_t Len)
{
    size_t i = 0;
    while (i < Len)
    {
        size_t Take = 64U - Ctx->BufLen;
        if (Take > Len - i) Take = Len - i;
        memcpy(Ctx->Buf + Ctx->BufLen, Data + i, Take);
        Ctx->BufLen += Take;
        Ctx->BitLen += (uint64_t)Take * 8ULL;
        i += Take;
        if (Ctx->BufLen == 64U)
        {
            Sha256Transform(Ctx->State, Ctx->Buf);
            Ctx->BufLen = 0U;
        }
    }
}

static void Sha256Final(SMB_SHA256_CTX *Ctx, uint8_t Out[32])
{
    uint64_t Bits = Ctx->BitLen;
    size_t i;

    Ctx->Buf[Ctx->BufLen++] = 0x80U;
    if (Ctx->BufLen > 56U)
    {
        memset(Ctx->Buf + Ctx->BufLen, 0, 64U - Ctx->BufLen);
        Sha256Transform(Ctx->State, Ctx->Buf);
        Ctx->BufLen = 0U;
    }
    memset(Ctx->Buf + Ctx->BufLen, 0, 56U - Ctx->BufLen);
    SmbStoreBe64(Ctx->Buf + 56U, Bits);
    Sha256Transform(Ctx->State, Ctx->Buf);
    for (i = 0; i < 8U; ++i)
        SmbStoreBe32(Out + i * 4U, Ctx->State[i]);
}

void Smb3HmacSha256(const uint8_t *Key, size_t KeyLen,
                    const uint8_t *Data, size_t DataLen,
                    uint8_t Out[32])
{
    uint8_t KBlock[64];
    uint8_t Pad[64];
    uint8_t Inner[32];
    SMB_SHA256_CTX Ctx;
    size_t i;

    memset(KBlock, 0, sizeof(KBlock));
    if (KeyLen > 64U)
    {
        Sha256Init(&Ctx);
        Sha256Update(&Ctx, Key, KeyLen);
        Sha256Final(&Ctx, KBlock);
    }
    else if (Key && KeyLen > 0U)
    {
        memcpy(KBlock, Key, KeyLen);
    }

    for (i = 0; i < 64U; ++i) Pad[i] = (uint8_t)(KBlock[i] ^ 0x36U);
    Sha256Init(&Ctx);
    Sha256Update(&Ctx, Pad, 64U);
    if (Data && DataLen > 0U)
        Sha256Update(&Ctx, Data, DataLen);
    Sha256Final(&Ctx, Inner);

    for (i = 0; i < 64U; ++i) Pad[i] = (uint8_t)(KBlock[i] ^ 0x5CU);
    Sha256Init(&Ctx);
    Sha256Update(&Ctx, Pad, 64U);
    Sha256Update(&Ctx, Inner, 32U);
    Sha256Final(&Ctx, Out);
}

static const uint64_t Sha512K[80] = {
    0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
    0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
    0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
    0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};

typedef struct _SMB_SHA512_CTX
{
    uint64_t State[8];
    uint64_t BitLen;
    uint8_t  Buf[128];
    size_t   BufLen;
} SMB_SHA512_CTX;

static void Sha512Transform(uint64_t State[8], const uint8_t Block[128])
{
    uint64_t w[80], a, b, c, d, e, f, g, h, t1, t2;
    size_t i;

    for (i = 0; i < 16U; ++i) w[i] = SmbLoadBe64(Block + i * 8U);
    for (i = 16U; i < 80U; ++i)
    {
        uint64_t s0 = SmbRotr64(w[i - 15U], 1U) ^ SmbRotr64(w[i - 15U], 8U) ^ (w[i - 15U] >> 7);
        uint64_t s1 = SmbRotr64(w[i - 2U], 19U) ^ SmbRotr64(w[i - 2U], 61U) ^ (w[i - 2U] >> 6);
        w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
    }
    a = State[0]; b = State[1]; c = State[2]; d = State[3];
    e = State[4]; f = State[5]; g = State[6]; h = State[7];
    for (i = 0; i < 80U; ++i)
    {
        uint64_t S1 = SmbRotr64(e, 14U) ^ SmbRotr64(e, 18U) ^ SmbRotr64(e, 41U);
        uint64_t ch = (e & f) ^ ((~e) & g);
        uint64_t S0 = SmbRotr64(a, 28U) ^ SmbRotr64(a, 34U) ^ SmbRotr64(a, 39U);
        uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
        t1 = h + S1 + ch + Sha512K[i] + w[i];
        t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    State[0] += a; State[1] += b; State[2] += c; State[3] += d;
    State[4] += e; State[5] += f; State[6] += g; State[7] += h;
}

static void Sha512Init(SMB_SHA512_CTX *Ctx)
{
    Ctx->State[0] = 0x6a09e667f3bcc908ULL; Ctx->State[1] = 0xbb67ae8584caa73bULL;
    Ctx->State[2] = 0x3c6ef372fe94f82bULL; Ctx->State[3] = 0xa54ff53a5f1d36f1ULL;
    Ctx->State[4] = 0x510e527fade682d1ULL; Ctx->State[5] = 0x9b05688c2b3e6c1fULL;
    Ctx->State[6] = 0x1f83d9abfb41bd6bULL; Ctx->State[7] = 0x5be0cd19137e2179ULL;
    Ctx->BitLen = 0ULL;
    Ctx->BufLen = 0U;
}

static void Sha512Update(SMB_SHA512_CTX *Ctx, const uint8_t *Data, size_t Len)
{
    size_t i = 0;
    while (i < Len)
    {
        size_t Take = 128U - Ctx->BufLen;
        if (Take > Len - i) Take = Len - i;
        memcpy(Ctx->Buf + Ctx->BufLen, Data + i, Take);
        Ctx->BufLen += Take;
        Ctx->BitLen += (uint64_t)Take * 8ULL;
        i += Take;
        if (Ctx->BufLen == 128U)
        {
            Sha512Transform(Ctx->State, Ctx->Buf);
            Ctx->BufLen = 0U;
        }
    }
}

static void Sha512Final(SMB_SHA512_CTX *Ctx, uint8_t Out[64])
{
    uint64_t Bits = Ctx->BitLen;
    size_t i;

    Ctx->Buf[Ctx->BufLen++] = 0x80U;
    if (Ctx->BufLen > 112U)
    {
        memset(Ctx->Buf + Ctx->BufLen, 0, 128U - Ctx->BufLen);
        Sha512Transform(Ctx->State, Ctx->Buf);
        Ctx->BufLen = 0U;
    }
    memset(Ctx->Buf + Ctx->BufLen, 0, 112U - Ctx->BufLen);
    SmbStoreBe64(Ctx->Buf + 112U, 0ULL);
    SmbStoreBe64(Ctx->Buf + 120U, Bits);
    Sha512Transform(Ctx->State, Ctx->Buf);
    for (i = 0; i < 8U; ++i)
        SmbStoreBe64(Out + i * 8U, Ctx->State[i]);
}

void Smb3Sha512(const uint8_t *Data, size_t Len, uint8_t Out[64])
{
    SMB_SHA512_CTX Ctx;
    Sha512Init(&Ctx);
    if (Data && Len > 0U)
        Sha512Update(&Ctx, Data, Len);
    Sha512Final(&Ctx, Out);
}

void Smb3PreauthHashInit(uint8_t Hash[64])
{
    if (Hash)
        memset(Hash, 0, 64U);
}

void Smb3PreauthHashUpdate(uint8_t Hash[64], const uint8_t *Msg, size_t MsgLen)
{
    SMB_SHA512_CTX Ctx;
    uint8_t Next[64];

    if (!Hash || !Msg || MsgLen == 0U)
        return;
    Sha512Init(&Ctx);
    Sha512Update(&Ctx, Hash, 64U);
    Sha512Update(&Ctx, Msg, MsgLen);
    Sha512Final(&Ctx, Next);
    memcpy(Hash, Next, 64U);
}

int Smb3KdfSp800108(const uint8_t *SessionKey, size_t SessionKeyLen,
                    const char *LabelWithNul, size_t LabelLen,
                    const uint8_t *Context, size_t ContextLen,
                    uint8_t *OutKey, size_t OutKeyLen)
{
    uint8_t Input[256];
    uint8_t Mac[32];
    size_t Pos = 0U;

    if (!SessionKey || SessionKeyLen == 0U || !LabelWithNul || LabelLen == 0U ||
        !Context || ContextLen == 0U || !OutKey || OutKeyLen == 0U || OutKeyLen > 32U)
    {
        return 0;
    }
    if (4U + LabelLen + 1U + ContextLen + 4U > sizeof(Input))
        return 0;

    SmbStoreBe32(Input + Pos, 1U);
    Pos += 4U;
    memcpy(Input + Pos, LabelWithNul, LabelLen);
    Pos += LabelLen;
    Input[Pos++] = 0x00U;
    memcpy(Input + Pos, Context, ContextLen);
    Pos += ContextLen;
    SmbStoreBe32(Input + Pos, (uint32_t)(OutKeyLen * 8U));
    Pos += 4U;

    Smb3HmacSha256(SessionKey, SessionKeyLen, Input, Pos, Mac);
    memcpy(OutKey, Mac, OutKeyLen);
    return 1;
}

int Smb3DeriveSessionKeys311(const uint8_t SessionKey[16],
                             const uint8_t PreauthHash[64],
                             SMB3_SESSION_KEYS *KeysOut)
{
    static const char LabelSign[] = "SMBSigningKey";
    static const char LabelC2S[] = "SMBC2SCipherKey";
    static const char LabelS2C[] = "SMBS2CCipherKey";

    if (!SessionKey || !PreauthHash || !KeysOut)
        return 0;

    memcpy(KeysOut->PreauthHash, PreauthHash, 64U);
    if (!Smb3KdfSp800108(SessionKey, 16U, LabelSign, sizeof(LabelSign), PreauthHash, 64U, KeysOut->SigningKey, 16U))
        return 0;
    if (!Smb3KdfSp800108(SessionKey, 16U, LabelC2S, sizeof(LabelC2S), PreauthHash, 64U, KeysOut->EncryptionKey, 16U))
        return 0;
    if (!Smb3KdfSp800108(SessionKey, 16U, LabelS2C, sizeof(LabelS2C), PreauthHash, 64U, KeysOut->DecryptionKey, 16U))
        return 0;
    return 1;
}

static const uint8_t AesSbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static uint8_t AesXtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80U) ? 0x1BU : 0x00U)); }

static void Aes128ExpandKey(const uint8_t Key[16], uint8_t Rk[176])
{
    static const uint8_t Rcon[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36 };
    size_t i;

    memcpy(Rk, Key, 16U);
    for (i = 16U; i < 176U; i += 4U)
    {
        uint8_t t[4];
        memcpy(t, Rk + i - 4U, 4U);
        if ((i % 16U) == 0U)
        {
            uint8_t tmp = t[0];
            t[0] = (uint8_t)(AesSbox[t[1]] ^ Rcon[(i / 16U) - 1U]);
            t[1] = AesSbox[t[2]];
            t[2] = AesSbox[t[3]];
            t[3] = AesSbox[tmp];
        }
        Rk[i + 0U] = (uint8_t)(Rk[i - 16U] ^ t[0]);
        Rk[i + 1U] = (uint8_t)(Rk[i - 15U] ^ t[1]);
        Rk[i + 2U] = (uint8_t)(Rk[i - 14U] ^ t[2]);
        Rk[i + 3U] = (uint8_t)(Rk[i - 13U] ^ t[3]);
    }
}

static void Aes128EncryptBlock(const uint8_t Rk[176], const uint8_t In[16], uint8_t Out[16])
{
    uint8_t s[16];
    size_t r, i;

    for (i = 0; i < 16U; ++i) s[i] = (uint8_t)(In[i] ^ Rk[i]);

    for (r = 1U; r <= 10U; ++r)
    {
        uint8_t t[16];
        for (i = 0; i < 16U; ++i) s[i] = AesSbox[s[i]];
        t[0]  = s[0];  t[4]  = s[4];  t[8]  = s[8];  t[12] = s[12];
        t[1]  = s[5];  t[5]  = s[9];  t[9]  = s[13]; t[13] = s[1];
        t[2]  = s[10]; t[6]  = s[14]; t[10] = s[2];  t[14] = s[6];
        t[3]  = s[15]; t[7]  = s[3];  t[11] = s[7];  t[15] = s[11];

        if (r < 10U)
        {
            for (i = 0; i < 16U; i += 4U)
            {
                uint8_t a0 = t[i], a1 = t[i + 1U], a2 = t[i + 2U], a3 = t[i + 3U];
                uint8_t xr = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);
                s[i + 0U] = (uint8_t)(a0 ^ xr ^ AesXtime((uint8_t)(a0 ^ a1)));
                s[i + 1U] = (uint8_t)(a1 ^ xr ^ AesXtime((uint8_t)(a1 ^ a2)));
                s[i + 2U] = (uint8_t)(a2 ^ xr ^ AesXtime((uint8_t)(a2 ^ a3)));
                s[i + 3U] = (uint8_t)(a3 ^ xr ^ AesXtime((uint8_t)(a3 ^ a0)));
            }
        }
        else
        {
            memcpy(s, t, 16U);
        }

        for (i = 0; i < 16U; ++i) s[i] ^= Rk[r * 16U + i];
    }
    memcpy(Out, s, 16U);
}

static void GhashMul(const uint8_t X[16], const uint8_t H[16], uint8_t Out[16])
{
    uint8_t Z[16];
    uint8_t V[16];
    size_t i, b;

    memset(Z, 0, 16U);
    memcpy(V, H, 16U);
    for (i = 0; i < 16U; ++i)
    {
        for (b = 0; b < 8U; ++b)
        {
            if (X[i] & (0x80U >> b))
            {
                size_t k;
                for (k = 0; k < 16U; ++k) Z[k] ^= V[k];
            }
            {
                uint8_t Lsb = (uint8_t)(V[15] & 1U);
                size_t k;
                for (k = 15U; k > 0U; --k)
                    V[k] = (uint8_t)((V[k] >> 1) | ((V[k - 1U] & 1U) << 7));
                V[0] >>= 1;
                if (Lsb)
                    V[0] ^= 0xE1U;
            }
        }
    }
    memcpy(Out, Z, 16U);
}

static void GhashUpdate(uint8_t Y[16], const uint8_t H[16], const uint8_t *Data, size_t Len)
{
    size_t Off = 0;
    while (Off < Len)
    {
        size_t Chunk = (Len - Off >= 16U) ? 16U : (Len - Off);
        size_t i;
        for (i = 0; i < Chunk; ++i) Y[i] ^= Data[Off + i];
        GhashMul(Y, H, Y);
        Off += Chunk;
    }
}

static void GcmCtrCrypt(const uint8_t Rk[176], const uint8_t Nonce[12],
                        const uint8_t *In, uint8_t *Out, size_t Len)
{
    uint8_t Ctr[16];
    uint8_t Ks[16];
    uint32_t Counter = 2U;
    size_t Off = 0;

    memcpy(Ctr, Nonce, 12U);
    while (Off < Len)
    {
        size_t Chunk = (Len - Off >= 16U) ? 16U : (Len - Off);
        size_t i;
        SmbStoreBe32(Ctr + 12U, Counter++);
        Aes128EncryptBlock(Rk, Ctr, Ks);
        for (i = 0; i < Chunk; ++i)
            Out[Off + i] = (uint8_t)(In[Off + i] ^ Ks[i]);
        Off += Chunk;
    }
}

static void GcmComputeTag(const uint8_t Rk[176], const uint8_t Nonce[12],
                          const uint8_t *Aad, size_t AadLen,
                          const uint8_t *Cipher, size_t CipherLen,
                          uint8_t TagOut[16])
{
    uint8_t Zero[16] = { 0 };
    uint8_t H[16];
    uint8_t Y[16] = { 0 };
    uint8_t J0[16];
    uint8_t S0[16];
    uint8_t LenBlk[16];
    size_t i;

    Aes128EncryptBlock(Rk, Zero, H);
    if (Aad && AadLen > 0U)
        GhashUpdate(Y, H, Aad, AadLen);
    if (Cipher && CipherLen > 0U)
        GhashUpdate(Y, H, Cipher, CipherLen);

    SmbStoreBe64(LenBlk, (uint64_t)AadLen * 8ULL);
    SmbStoreBe64(LenBlk + 8U, (uint64_t)CipherLen * 8ULL);
    GhashUpdate(Y, H, LenBlk, 16U);

    memcpy(J0, Nonce, 12U);
    SmbStoreBe32(J0 + 12U, 1U);
    Aes128EncryptBlock(Rk, J0, S0);
    for (i = 0; i < 16U; ++i)
        TagOut[i] = (uint8_t)(Y[i] ^ S0[i]);
}

void Smb3Aes128GcmSeal(const uint8_t Key[16],
                       const uint8_t Nonce[12],
                       const uint8_t *Aad, size_t AadLen,
                       const uint8_t *Plain, size_t PlainLen,
                       uint8_t *CipherOut,
                       uint8_t TagOut[16])
{
    uint8_t Rk[176];
    Aes128ExpandKey(Key, Rk);
    if (PlainLen > 0U)
        GcmCtrCrypt(Rk, Nonce, Plain, CipherOut, PlainLen);
    GcmComputeTag(Rk, Nonce, Aad, AadLen, CipherOut, PlainLen, TagOut);
}

int Smb3Aes128GcmOpen(const uint8_t Key[16],
                      const uint8_t Nonce[12],
                      const uint8_t *Aad, size_t AadLen,
                      const uint8_t *Cipher, size_t CipherLen,
                      const uint8_t Tag[16],
                      uint8_t *PlainOut)
{
    uint8_t Rk[176];
    uint8_t Expected[16];
    uint8_t Diff = 0U;
    size_t i;

    Aes128ExpandKey(Key, Rk);
    GcmComputeTag(Rk, Nonce, Aad, AadLen, Cipher, CipherLen, Expected);
    for (i = 0; i < 16U; ++i)
        Diff |= (uint8_t)(Expected[i] ^ Tag[i]);
    if (Diff != 0U)
        return 0;

    if (CipherLen > 0U)
        GcmCtrCrypt(Rk, Nonce, Cipher, PlainOut, CipherLen);
    return 1;
}

size_t Smb3EncryptTransformMessage(const uint8_t EncKey[16],
                                   uint64_t SessionId,
                                   const uint8_t Nonce12[12],
                                   const uint8_t *PlainSmb2,
                                   size_t PlainLen,
                                   uint8_t *OutBuf,
                                   size_t OutCap)
{
    SMB3_TRANSFORM_HEADER Hdr;
    uint8_t Tag[16];

    if (!EncKey || !Nonce12 || !PlainSmb2 || !OutBuf || SessionId == 0ULL || PlainLen == 0U)
        return 0U;
    if (PlainLen > 0xFFFFFFFFU || OutCap < SMB2_TRANSFORM_HDR_SIZE + PlainLen)
        return 0U;

    memset(&Hdr, 0, sizeof(Hdr));
    memcpy(Hdr.Nonce, Nonce12, 12U);
    Hdr.OriginalMessageSize = (uint32_t)PlainLen;
    Hdr.Flags = SMB2_TRANSFORM_FLAG_ENCRYPTED;
    Hdr.SessionId = SessionId;

    if (Smb3EncodeTransformHeader(&Hdr, OutBuf, OutCap) != SMB2_TRANSFORM_HDR_SIZE)
        return 0U;

    Smb3Aes128GcmSeal(EncKey,
                      Nonce12,
                      OutBuf + 20U,
                      SMB2_TRANSFORM_HDR_SIZE - 20U,
                      PlainSmb2,
                      PlainLen,
                      OutBuf + SMB2_TRANSFORM_HDR_SIZE,
                      Tag);
    memcpy(OutBuf + 4U, Tag, 16U);
    return SMB2_TRANSFORM_HDR_SIZE + PlainLen;
}

size_t Smb3DecryptTransformMessage(const uint8_t DecKey[16],
                                   uint64_t ExpectedSessionId,
                                   const uint8_t *TransformMsg,
                                   size_t TransformLen,
                                   uint8_t *OutPlain,
                                   size_t OutCap)
{
    SMB3_TRANSFORM_HEADER Hdr;

    if (!DecKey || !TransformMsg || !OutPlain || ExpectedSessionId == 0ULL)
        return 0U;
    if (!Smb3ParseTransformHeader(TransformMsg, TransformLen, &Hdr))
        return 0U;
    if (Hdr.SessionId != ExpectedSessionId)
        return 0U;
    if (OutCap < (size_t)Hdr.OriginalMessageSize)
        return 0U;

    if (!Smb3Aes128GcmOpen(DecKey,
                           Hdr.Nonce,
                           TransformMsg + 20U,
                           SMB2_TRANSFORM_HDR_SIZE - 20U,
                           TransformMsg + SMB2_TRANSFORM_HDR_SIZE,
                           (size_t)Hdr.OriginalMessageSize,
                           Hdr.Signature,
                           OutPlain))
    {
        return 0U;
    }

    return (size_t)Hdr.OriginalMessageSize;
}
