/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room FIPS 197 AES-256, IEEE 1619 XTS-AES-256, SHA-256, HMAC & PBKDF2
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "fvevol.h"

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

static const uint8_t AesInvSbox[256] = {
    0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
    0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
    0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
    0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
    0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
    0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
    0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
    0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
    0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
    0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
    0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
    0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
    0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
    0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
    0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
    0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

static const uint8_t AesRcon[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36 };

static uint8_t Xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00)); }
static uint8_t Gmul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) { if (b & 1) r ^= a; a = Xtime(a); b >>= 1; }
    return r;
}

static uint32_t SubWord(uint32_t w)
{
    return ((uint32_t)AesSbox[(w >> 24) & 0xFF] << 24) |
           ((uint32_t)AesSbox[(w >> 16) & 0xFF] << 16) |
           ((uint32_t)AesSbox[(w >> 8) & 0xFF] << 8) |
           ((uint32_t)AesSbox[w & 0xFF]);
}

static uint32_t RotWord(uint32_t w) { return (w << 8) | (w >> 24); }

void FveAes256Init(FVE_AES256_CTX *Ctx, const uint8_t Key[32])
{
    uint32_t *w = Ctx->EncRoundKeys;
    int i;
    for (i = 0; i < 8; ++i)
    {
        w[i] = ((uint32_t)Key[4*i] << 24) | ((uint32_t)Key[4*i+1] << 16) |
               ((uint32_t)Key[4*i+2] << 8) | (uint32_t)Key[4*i+3];
    }
    for (i = 8; i < 60; ++i)
    {
        uint32_t t = w[i - 1];
        if ((i % 8) == 0)
            t = SubWord(RotWord(t)) ^ ((uint32_t)AesRcon[i/8 - 1] << 24);
        else if ((i % 8) == 4)
            t = SubWord(t);
        w[i] = w[i - 8] ^ t;
    }
    memcpy(Ctx->DecRoundKeys, w, sizeof(Ctx->DecRoundKeys));
}

static void AddRoundKey(uint8_t s[16], const uint32_t rk[4])
{
    int c;
    for (c = 0; c < 4; ++c)
    {
        s[4*c+0] ^= (uint8_t)(rk[c] >> 24);
        s[4*c+1] ^= (uint8_t)(rk[c] >> 16);
        s[4*c+2] ^= (uint8_t)(rk[c] >> 8);
        s[4*c+3] ^= (uint8_t)(rk[c]);
    }
}

void FveAes256EncryptBlock(const FVE_AES256_CTX *Ctx, const uint8_t In[16], uint8_t Out[16])
{
    uint8_t s[16], t[16];
    int r, c;
    memcpy(s, In, 16);
    AddRoundKey(s, &Ctx->EncRoundKeys[0]);
    for (r = 1; r <= 14; ++r)
    {
        for (c = 0; c < 16; ++c) s[c] = AesSbox[s[c]];
        /* ShiftRows */
        t[0]=s[0]; t[1]=s[5]; t[2]=s[10]; t[3]=s[15];
        t[4]=s[4]; t[5]=s[9]; t[6]=s[14]; t[7]=s[3];
        t[8]=s[8]; t[9]=s[13]; t[10]=s[2]; t[11]=s[7];
        t[12]=s[12]; t[13]=s[1]; t[14]=s[6]; t[15]=s[11];
        if (r < 14)
        {
            for (c = 0; c < 4; ++c)
            {
                uint8_t a0=t[4*c], a1=t[4*c+1], a2=t[4*c+2], a3=t[4*c+3];
                s[4*c+0] = Gmul(a0,2)^Gmul(a1,3)^a2^a3;
                s[4*c+1] = a0^Gmul(a1,2)^Gmul(a2,3)^a3;
                s[4*c+2] = a0^a1^Gmul(a2,2)^Gmul(a3,3);
                s[4*c+3] = Gmul(a0,3)^a1^a2^Gmul(a3,2);
            }
        }
        else
        {
            memcpy(s, t, 16);
        }
        AddRoundKey(s, &Ctx->EncRoundKeys[4*r]);
    }
    memcpy(Out, s, 16);
}

void FveAes256DecryptBlock(const FVE_AES256_CTX *Ctx, const uint8_t In[16], uint8_t Out[16])
{
    uint8_t s[16], t[16];
    int r, c;
    memcpy(s, In, 16);
    AddRoundKey(s, &Ctx->DecRoundKeys[56]);
    for (r = 13; r >= 0; --r)
    {
        /* InvShiftRows */
        t[0]=s[0]; t[1]=s[13]; t[2]=s[10]; t[3]=s[7];
        t[4]=s[4]; t[5]=s[1]; t[6]=s[14]; t[7]=s[11];
        t[8]=s[8]; t[9]=s[5]; t[10]=s[2]; t[11]=s[15];
        t[12]=s[12]; t[13]=s[9]; t[14]=s[6]; t[15]=s[3];
        for (c = 0; c < 16; ++c) s[c] = AesInvSbox[t[c]];
        AddRoundKey(s, &Ctx->DecRoundKeys[4*r]);
        if (r > 0)
        {
            for (c = 0; c < 4; ++c)
            {
                uint8_t a0=s[4*c], a1=s[4*c+1], a2=s[4*c+2], a3=s[4*c+3];
                t[4*c+0] = Gmul(a0,14)^Gmul(a1,11)^Gmul(a2,13)^Gmul(a3,9);
                t[4*c+1] = Gmul(a0,9)^Gmul(a1,14)^Gmul(a2,11)^Gmul(a3,13);
                t[4*c+2] = Gmul(a0,13)^Gmul(a1,9)^Gmul(a2,14)^Gmul(a3,11);
                t[4*c+3] = Gmul(a0,11)^Gmul(a1,13)^Gmul(a2,9)^Gmul(a3,14);
            }
            memcpy(s, t, 16);
        }
    }
    memcpy(Out, s, 16);
}

void FveXts256Init(FVE_XTS256_CTX *Ctx, const uint8_t Key[FVEVOL_XTS_KEY_BYTES])
{
    FveAes256Init(&Ctx->DataKey, Key);
    FveAes256Init(&Ctx->TweakKey, Key + 32);
}

static void XtsMulAlpha(uint8_t Tweak[16])
{
    uint8_t Carry = 0, Next;
    int i;
    for (i = 0; i < 16; ++i)
    {
        Next = (uint8_t)((Tweak[i] >> 7) & 1U);
        Tweak[i] = (uint8_t)((Tweak[i] << 1) | Carry);
        Carry = Next;
    }
    if (Carry)
        Tweak[0] ^= 0x87;
}

int FveXts256CryptSector(const FVE_XTS256_CTX *Ctx, uint64_t SectorIndex,
                         const uint8_t *In, uint8_t *Out, size_t Length, int Encrypt)
{
    uint8_t Tweak[16], Block[16];
    size_t Offset, i;

    if (!Ctx || !In || !Out || Length < 16 || (Length & 15) != 0)
        return 0;

    memset(Tweak, 0, sizeof(Tweak));
    for (i = 0; i < 8; ++i)
        Tweak[i] = (uint8_t)((SectorIndex >> (8 * i)) & 0xFFU);
    FveAes256EncryptBlock(&Ctx->TweakKey, Tweak, Tweak);

    for (Offset = 0; Offset < Length; Offset += 16)
    {
        for (i = 0; i < 16; ++i)
            Block[i] = In[Offset + i] ^ Tweak[i];
        if (Encrypt)
            FveAes256EncryptBlock(&Ctx->DataKey, Block, Block);
        else
            FveAes256DecryptBlock(&Ctx->DataKey, Block, Block);
        for (i = 0; i < 16; ++i)
            Out[Offset + i] = Block[i] ^ Tweak[i];
        XtsMulAlpha(Tweak);
    }
    return 1;
}

/* FIPS 180-4 SHA-256 */
static const uint32_t Sha256K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static uint32_t Ror32(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void Sha256Compress(uint32_t h[8], const uint8_t b[64])
{
    uint32_t w[64], a, bv, c, d, e, f, g, hv;
    int i;
    for (i = 0; i < 16; ++i)
        w[i] = ((uint32_t)b[4*i]<<24)|((uint32_t)b[4*i+1]<<16)|((uint32_t)b[4*i+2]<<8)|b[4*i+3];
    for (i = 16; i < 64; ++i)
    {
        uint32_t s0 = Ror32(w[i-15],7)^Ror32(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1 = Ror32(w[i-2],17)^Ror32(w[i-2],19)^(w[i-2]>>10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a=h[0]; bv=h[1]; c=h[2]; d=h[3]; e=h[4]; f=h[5]; g=h[6]; hv=h[7];
    for (i = 0; i < 64; ++i)
    {
        uint32_t S1 = Ror32(e,6)^Ror32(e,11)^Ror32(e,25);
        uint32_t ch = (e&f)^((~e)&g);
        uint32_t t1 = hv + S1 + ch + Sha256K[i] + w[i];
        uint32_t S0 = Ror32(a,2)^Ror32(a,13)^Ror32(a,22);
        uint32_t maj = (a&bv)^(a&c)^(bv&c);
        uint32_t t2 = S0 + maj;
        hv=g; g=f; f=e; e=d+t1; d=c; c=bv; bv=a; a=t1+t2;
    }
    h[0]+=a; h[1]+=bv; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hv;
}

typedef struct _SHA256_STATE { uint32_t H[8]; uint64_t Total; uint8_t Buf[64]; size_t Used; } SHA256_STATE;

static void Sha256Init(SHA256_STATE *S)
{
    static const uint32_t Iv[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    memcpy(S->H, Iv, sizeof(Iv));
    S->Total = 0;
    S->Used = 0;
}

static void Sha256Update(SHA256_STATE *S, const uint8_t *Data, size_t Len)
{
    S->Total += Len;
    while (Len > 0)
    {
        size_t Take = 64 - S->Used;
        if (Take > Len) Take = Len;
        memcpy(S->Buf + S->Used, Data, Take);
        S->Used += Take; Data += Take; Len -= Take;
        if (S->Used == 64) { Sha256Compress(S->H, S->Buf); S->Used = 0; }
    }
}

static void Sha256Final(SHA256_STATE *S, uint8_t Out[32])
{
    uint64_t Bits = S->Total * 8;
    int i;
    S->Buf[S->Used++] = 0x80;
    if (S->Used > 56)
    {
        memset(S->Buf + S->Used, 0, 64 - S->Used);
        Sha256Compress(S->H, S->Buf);
        S->Used = 0;
    }
    memset(S->Buf + S->Used, 0, 56 - S->Used);
    for (i = 0; i < 8; ++i) S->Buf[56 + i] = (uint8_t)(Bits >> (56 - 8 * i));
    Sha256Compress(S->H, S->Buf);
    for (i = 0; i < 8; ++i)
    {
        Out[4*i+0] = (uint8_t)(S->H[i] >> 24); Out[4*i+1] = (uint8_t)(S->H[i] >> 16);
        Out[4*i+2] = (uint8_t)(S->H[i] >> 8);  Out[4*i+3] = (uint8_t)(S->H[i]);
    }
}

void FveSha256(const uint8_t *Data, size_t Len, uint8_t Out[32])
{
    SHA256_STATE S;
    Sha256Init(&S);
    if (Data && Len) Sha256Update(&S, Data, Len);
    Sha256Final(&S, Out);
}

void FveHmacSha256(const uint8_t *Key, size_t KeyLen, const uint8_t *Data, size_t DataLen, uint8_t Out[32])
{
    uint8_t K[64], Pad[64], Inner[32];
    SHA256_STATE S;
    size_t i;

    memset(K, 0, sizeof(K));
    if (KeyLen > 64) FveSha256(Key, KeyLen, K);
    else if (Key && KeyLen) memcpy(K, Key, KeyLen);

    for (i = 0; i < 64; ++i) Pad[i] = K[i] ^ 0x36;
    Sha256Init(&S); Sha256Update(&S, Pad, 64);
    if (Data && DataLen) Sha256Update(&S, Data, DataLen);
    Sha256Final(&S, Inner);

    for (i = 0; i < 64; ++i) Pad[i] = K[i] ^ 0x5c;
    Sha256Init(&S); Sha256Update(&S, Pad, 64);
    Sha256Update(&S, Inner, 32);
    Sha256Final(&S, Out);
}

void FvePbkdf2Sha256(const uint8_t *Password, size_t PassLen, const uint8_t *Salt, size_t SaltLen,
                     uint32_t Iterations, uint8_t *Out, size_t OutLen)
{
    uint32_t BlockIdx = 1;
    size_t Pos = 0;
    uint8_t SaltBuf[128];

    if (!Out || OutLen == 0 || Iterations == 0 || SaltLen + 4 > sizeof(SaltBuf))
        return;

    memcpy(SaltBuf, Salt, SaltLen);
    while (Pos < OutLen)
    {
        uint8_t U[32], T[32];
        uint32_t Iter;
        size_t Copy, j;

        SaltBuf[SaltLen + 0] = (uint8_t)(BlockIdx >> 24);
        SaltBuf[SaltLen + 1] = (uint8_t)(BlockIdx >> 16);
        SaltBuf[SaltLen + 2] = (uint8_t)(BlockIdx >> 8);
        SaltBuf[SaltLen + 3] = (uint8_t)(BlockIdx);
        FveHmacSha256(Password, PassLen, SaltBuf, SaltLen + 4, U);
        memcpy(T, U, 32);
        for (Iter = 1; Iter < Iterations; ++Iter)
        {
            FveHmacSha256(Password, PassLen, U, 32, U);
            for (j = 0; j < 32; ++j) T[j] ^= U[j];
        }
        Copy = OutLen - Pos;
        if (Copy > 32) Copy = 32;
        memcpy(Out + Pos, T, Copy);
        Pos += Copy;
        ++BlockIdx;
    }
}
