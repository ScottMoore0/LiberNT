/*
 * PROJECT:     LiberNT WireGuard Virtual TUN Adapter (wintun.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WireGuard Type 4 ChaCha20-Poly1305 transport framing and 64-bit anti-replay window
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "wintun_wg.h"

static uint32_t WgLoadLe32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t WgLoadLe64(const uint8_t *p)
{
    return (uint64_t)WgLoadLe32(p) | ((uint64_t)WgLoadLe32(p + 4U) << 32);
}

static void WgStoreLe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void WgStoreLe64(uint8_t *p, uint64_t v)
{
    WgStoreLe32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    WgStoreLe32(p + 4U, (uint32_t)(v >> 32));
}

static uint32_t WgRotl32(uint32_t x, uint32_t n)
{
    return (x << n) | (x >> (32U - n));
}

static void WgQuarterRound(uint32_t s[16], uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    s[a] += s[b]; s[d] ^= s[a]; s[d] = WgRotl32(s[d], 16U);
    s[c] += s[d]; s[b] ^= s[c]; s[b] = WgRotl32(s[b], 12U);
    s[a] += s[b]; s[d] ^= s[a]; s[d] = WgRotl32(s[d], 8U);
    s[c] += s[d]; s[b] ^= s[c]; s[b] = WgRotl32(s[b], 7U);
}

static void WgChaCha20Block(const uint8_t Key[32], uint32_t Counter, const uint8_t Nonce[12], uint8_t Out[64])
{
    uint32_t State[16];
    uint32_t Work[16];
    uint32_t i;

    State[0] = 0x61707865U;
    State[1] = 0x3320646EU;
    State[2] = 0x79622D32U;
    State[3] = 0x6B206574U;
    for (i = 0; i < 8U; ++i)
        State[4U + i] = WgLoadLe32(Key + (i * 4U));
    State[12] = Counter;
    State[13] = WgLoadLe32(Nonce);
    State[14] = WgLoadLe32(Nonce + 4U);
    State[15] = WgLoadLe32(Nonce + 8U);

    memcpy(Work, State, sizeof(State));
    for (i = 0; i < 10U; ++i)
    {
        WgQuarterRound(Work, 0, 4, 8, 12);
        WgQuarterRound(Work, 1, 5, 9, 13);
        WgQuarterRound(Work, 2, 6, 10, 14);
        WgQuarterRound(Work, 3, 7, 11, 15);
        WgQuarterRound(Work, 0, 5, 10, 15);
        WgQuarterRound(Work, 1, 6, 11, 12);
        WgQuarterRound(Work, 2, 7, 8, 13);
        WgQuarterRound(Work, 3, 4, 9, 14);
    }

    for (i = 0; i < 16U; ++i)
        WgStoreLe32(Out + (i * 4U), Work[i] + State[i]);
}

static void WgChaCha20Xor(const uint8_t Key[32], uint32_t Counter, const uint8_t Nonce[12],
                         const uint8_t *In, uint8_t *Out, size_t Len)
{
    uint8_t Stream[64];
    size_t Off = 0;

    while (Off < Len)
    {
        size_t Chunk = (Len - Off > 64U) ? 64U : (Len - Off);
        size_t i;

        WgChaCha20Block(Key, Counter++, Nonce, Stream);
        for (i = 0; i < Chunk; ++i)
            Out[Off + i] = (uint8_t)(In[Off + i] ^ Stream[i]);
        Off += Chunk;
    }
}

typedef struct _WG_POLY1305_CTX
{
    uint32_t r[5];
    uint32_t h[5];
    uint32_t pad[4];
} WG_POLY1305_CTX;

static void WgPoly1305Init(WG_POLY1305_CTX *Ctx, const uint8_t Key[32])
{
    Ctx->r[0] = (WgLoadLe32(Key + 0U)) & 0x3FFFFFFU;
    Ctx->r[1] = (WgLoadLe32(Key + 3U) >> 2) & 0x3FFFF03U;
    Ctx->r[2] = (WgLoadLe32(Key + 6U) >> 4) & 0x3FFC0FFU;
    Ctx->r[3] = (WgLoadLe32(Key + 9U) >> 6) & 0x3F03FFFU;
    Ctx->r[4] = (WgLoadLe32(Key + 12U) >> 8) & 0x00FFFFFU;

    memset(Ctx->h, 0, sizeof(Ctx->h));
    Ctx->pad[0] = WgLoadLe32(Key + 16U);
    Ctx->pad[1] = WgLoadLe32(Key + 20U);
    Ctx->pad[2] = WgLoadLe32(Key + 24U);
    Ctx->pad[3] = WgLoadLe32(Key + 28U);
}

static void WgPoly1305Block(WG_POLY1305_CTX *Ctx, const uint8_t Block[16], uint32_t HiBit)
{
    uint32_t r0 = Ctx->r[0], r1 = Ctx->r[1], r2 = Ctx->r[2], r3 = Ctx->r[3], r4 = Ctx->r[4];
    uint32_t s1 = r1 * 5U, s2 = r2 * 5U, s3 = r3 * 5U, s4 = r4 * 5U;
    uint32_t h0 = Ctx->h[0], h1 = Ctx->h[1], h2 = Ctx->h[2], h3 = Ctx->h[3], h4 = Ctx->h[4];
    uint64_t d0, d1, d2, d3, d4;
    uint32_t c;

    h0 += (WgLoadLe32(Block + 0U)) & 0x3FFFFFFU;
    h1 += (WgLoadLe32(Block + 3U) >> 2) & 0x3FFFFFFU;
    h2 += (WgLoadLe32(Block + 6U) >> 4) & 0x3FFFFFFU;
    h3 += (WgLoadLe32(Block + 9U) >> 6) & 0x3FFFFFFU;
    h4 += (WgLoadLe32(Block + 12U) >> 8) | HiBit;

    d0 = (uint64_t)h0 * r0 + (uint64_t)h1 * s4 + (uint64_t)h2 * s3 + (uint64_t)h3 * s2 + (uint64_t)h4 * s1;
    d1 = (uint64_t)h0 * r1 + (uint64_t)h1 * r0 + (uint64_t)h2 * s4 + (uint64_t)h3 * s3 + (uint64_t)h4 * s2;
    d2 = (uint64_t)h0 * r2 + (uint64_t)h1 * r1 + (uint64_t)h2 * r0 + (uint64_t)h3 * s4 + (uint64_t)h4 * s3;
    d3 = (uint64_t)h0 * r3 + (uint64_t)h1 * r2 + (uint64_t)h2 * r1 + (uint64_t)h3 * r0 + (uint64_t)h4 * s4;
    d4 = (uint64_t)h0 * r4 + (uint64_t)h1 * r3 + (uint64_t)h2 * r2 + (uint64_t)h3 * r1 + (uint64_t)h4 * r0;

    c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3FFFFFFU;
    d1 += c; c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3FFFFFFU;
    d2 += c; c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3FFFFFFU;
    d3 += c; c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3FFFFFFU;
    d4 += c; c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3FFFFFFU;
    h0 += c * 5U; c = h0 >> 26; h0 &= 0x3FFFFFFU;
    h1 += c;

    Ctx->h[0] = h0; Ctx->h[1] = h1; Ctx->h[2] = h2; Ctx->h[3] = h3; Ctx->h[4] = h4;
}

static void WgPoly1305UpdatePadded(WG_POLY1305_CTX *Ctx, const uint8_t *Data, size_t Len)
{
    size_t Off = 0;

    while (Off + 16U <= Len)
    {
        WgPoly1305Block(Ctx, Data + Off, 1U << 24);
        Off += 16U;
    }
    if (Off < Len)
    {
        uint8_t Tail[16];
        memset(Tail, 0, sizeof(Tail));
        memcpy(Tail, Data + Off, Len - Off);
        WgPoly1305Block(Ctx, Tail, 1U << 24);
    }
}

static void WgPoly1305Finish(WG_POLY1305_CTX *Ctx, uint8_t Tag[16])
{
    uint32_t h0 = Ctx->h[0], h1 = Ctx->h[1], h2 = Ctx->h[2], h3 = Ctx->h[3], h4 = Ctx->h[4];
    uint32_t c, g0, g1, g2, g3, g4, mask;
    uint64_t f;

    c = h1 >> 26; h1 &= 0x3FFFFFFU;
    h2 += c; c = h2 >> 26; h2 &= 0x3FFFFFFU;
    h3 += c; c = h3 >> 26; h3 &= 0x3FFFFFFU;
    h4 += c; c = h4 >> 26; h4 &= 0x3FFFFFFU;
    h0 += c * 5U; c = h0 >> 26; h0 &= 0x3FFFFFFU;
    h1 += c;

    g0 = h0 + 5U; c = g0 >> 26; g0 &= 0x3FFFFFFU;
    g1 = h1 + c; c = g1 >> 26; g1 &= 0x3FFFFFFU;
    g2 = h2 + c; c = g2 >> 26; g2 &= 0x3FFFFFFU;
    g3 = h3 + c; c = g3 >> 26; g3 &= 0x3FFFFFFU;
    g4 = h4 + c - (1U << 26);

    mask = (g4 >> 31) - 1U;
    g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
    mask = ~mask;
    h0 = (h0 & mask) | g0;
    h1 = (h1 & mask) | g1;
    h2 = (h2 & mask) | g2;
    h3 = (h3 & mask) | g3;
    h4 = (h4 & mask) | g4;

    h0 = (h0 | (h1 << 26));
    h1 = ((h1 >> 6) | (h2 << 20));
    h2 = ((h2 >> 12) | (h3 << 14));
    h3 = ((h3 >> 18) | (h4 << 8));

    f = (uint64_t)h0 + Ctx->pad[0]; h0 = (uint32_t)f;
    f = (uint64_t)h1 + Ctx->pad[1] + (f >> 32); h1 = (uint32_t)f;
    f = (uint64_t)h2 + Ctx->pad[2] + (f >> 32); h2 = (uint32_t)f;
    f = (uint64_t)h3 + Ctx->pad[3] + (f >> 32); h3 = (uint32_t)f;

    WgStoreLe32(Tag + 0U, h0);
    WgStoreLe32(Tag + 4U, h1);
    WgStoreLe32(Tag + 8U, h2);
    WgStoreLe32(Tag + 12U, h3);
}

static void WgComputeAeadTag(const uint8_t Key[32], const uint8_t Nonce[12],
                             const uint8_t *Aad, size_t AadLen,
                             const uint8_t *Cipher, size_t CipherLen,
                             uint8_t TagOut[16])
{
    uint8_t Otk[64];
    uint8_t Lens[16];
    WG_POLY1305_CTX Poly;

    WgChaCha20Block(Key, 0U, Nonce, Otk);
    WgPoly1305Init(&Poly, Otk);
    if (Aad && AadLen > 0U)
        WgPoly1305UpdatePadded(&Poly, Aad, AadLen);
    if (Cipher && CipherLen > 0U)
        WgPoly1305UpdatePadded(&Poly, Cipher, CipherLen);
    WgStoreLe64(Lens, (uint64_t)AadLen);
    WgStoreLe64(Lens + 8U, (uint64_t)CipherLen);
    WgPoly1305Block(&Poly, Lens, 1U << 24);
    WgPoly1305Finish(&Poly, TagOut);
}

void WintunChaCha20Poly1305Seal(const uint8_t Key[32],
                                const uint8_t Nonce[12],
                                const uint8_t *Aad,
                                size_t AadLen,
                                const uint8_t *Plain,
                                size_t PlainLen,
                                uint8_t *CipherOut,
                                uint8_t TagOut[16])
{
    if (PlainLen > 0U)
        WgChaCha20Xor(Key, 1U, Nonce, Plain, CipherOut, PlainLen);
    WgComputeAeadTag(Key, Nonce, Aad, AadLen, CipherOut, PlainLen, TagOut);
}

int WintunChaCha20Poly1305Open(const uint8_t Key[32],
                               const uint8_t Nonce[12],
                               const uint8_t *Aad,
                               size_t AadLen,
                               const uint8_t *Cipher,
                               size_t CipherLen,
                               const uint8_t Tag[16],
                               uint8_t *PlainOut)
{
    uint8_t Expected[16];
    uint8_t Diff = 0U;
    size_t i;

    WgComputeAeadTag(Key, Nonce, Aad, AadLen, Cipher, CipherLen, Expected);
    for (i = 0; i < 16U; ++i)
        Diff |= (uint8_t)(Expected[i] ^ Tag[i]);
    if (Diff != 0U)
        return 0;

    if (CipherLen > 0U)
        WgChaCha20Xor(Key, 1U, Nonce, Cipher, PlainOut, CipherLen);
    return 1;
}

void WintunReplayInit(WINTUN_REPLAY_WINDOW *Win)
{
    if (!Win)
        return;
    memset(Win, 0, sizeof(*Win));
}

int WintunReplayCheckAndUpdate(WINTUN_REPLAY_WINDOW *Win, uint64_t Counter)
{
    if (!Win)
        return 0;

    if (!Win->Initialized)
    {
        Win->Initialized = 1;
        Win->MaxCounter = Counter;
        Win->Bitmap = 1ULL;
        return 1;
    }

    if (Counter > Win->MaxCounter)
    {
        uint64_t Shift = Counter - Win->MaxCounter;
        if (Shift >= 64ULL)
            Win->Bitmap = 1ULL;
        else
            Win->Bitmap = (Win->Bitmap << Shift) | 1ULL;
        Win->MaxCounter = Counter;
        return 1;
    }

    if (Win->MaxCounter - Counter >= 64ULL)
        return 0;

    {
        uint64_t Bit = 1ULL << (Win->MaxCounter - Counter);
        if ((Win->Bitmap & Bit) != 0ULL)
            return 0;
        Win->Bitmap |= Bit;
        return 1;
    }
}

int WintunWgSessionInit(WINTUN_WG_SESSION *Session, const WINTUN_WG_SESSION_CONFIG *Config)
{
    if (!Session || !Config || Config->LocalIndex == 0U || Config->RemoteIndex == 0U)
        return WINTUN_WG_ERR_INVALID;

    memset(Session, 0, sizeof(*Session));
    Session->Active = 1U;
    Session->LocalIndex = Config->LocalIndex;
    Session->RemoteIndex = Config->RemoteIndex;
    memcpy(Session->SendKey, Config->SendKey, WINTUN_WG_KEY_SIZE);
    memcpy(Session->RecvKey, Config->RecvKey, WINTUN_WG_KEY_SIZE);
    WintunReplayInit(&Session->Replay);
    return WINTUN_WG_OK;
}

static uint32_t WgAlign16(uint32_t Len)
{
    return (Len + (WINTUN_WG_PAD_ALIGN - 1U)) & ~(WINTUN_WG_PAD_ALIGN - 1U);
}

int WintunWgSealTransport(WINTUN_WG_SESSION *Session,
                          const uint8_t *IpPacket,
                          uint32_t IpLen,
                          uint8_t *OutFrame,
                          uint32_t OutCap,
                          uint32_t *OutLen)
{
    uint32_t PaddedLen;
    uint32_t TotalLen;
    uint8_t Nonce[12];
    uint8_t PlainPad[WINTUN_DEFAULT_MTU + WINTUN_WG_PAD_ALIGN];

    if (!Session || !Session->Active || !IpPacket || !OutFrame || !OutLen)
        return WINTUN_WG_ERR_INVALID;
    *OutLen = 0U;

    if (WintunValidateIpPacket(IpPacket, IpLen, WINTUN_DEFAULT_MTU, NULL) != WINTUN_OK)
        return WINTUN_WG_ERR_INVALID;

    PaddedLen = WgAlign16(IpLen);
    TotalLen = WINTUN_WG_HDR_SIZE + PaddedLen + WINTUN_WG_TAG_SIZE;
    if (OutCap < TotalLen)
        return WINTUN_WG_ERR_BUFFER_SMALL;

    memset(PlainPad, 0, PaddedLen);
    memcpy(PlainPad, IpPacket, IpLen);

    OutFrame[0] = (uint8_t)WINTUN_WG_MSG_TRANSPORT;
    OutFrame[1] = 0U;
    OutFrame[2] = 0U;
    OutFrame[3] = 0U;
    WgStoreLe32(OutFrame + 4U, Session->RemoteIndex);
    WgStoreLe64(OutFrame + 8U, Session->SendCounter);

    memset(Nonce, 0, 4U);
    WgStoreLe64(Nonce + 4U, Session->SendCounter);

    WintunChaCha20Poly1305Seal(Session->SendKey,
                               Nonce,
                               NULL,
                               0U,
                               PlainPad,
                               PaddedLen,
                               OutFrame + WINTUN_WG_HDR_SIZE,
                               OutFrame + WINTUN_WG_HDR_SIZE + PaddedLen);

    Session->SendCounter++;
    Session->PacketsSealed++;
    *OutLen = TotalLen;
    return WINTUN_WG_OK;
}

int WintunWgOpenTransport(WINTUN_WG_SESSION *Session,
                          const uint8_t *Frame,
                          uint32_t FrameLen,
                          uint8_t *OutIp,
                          uint32_t OutCap,
                          uint32_t *OutIpLen)
{
    uint32_t RecvIdx;
    uint64_t Counter;
    uint32_t CipherLen;
    uint8_t Nonce[12];
    uint8_t PlainPad[WINTUN_DEFAULT_MTU + WINTUN_WG_PAD_ALIGN];
    uint32_t IpLen = 0U;
    uint8_t IpVer = 0U;

    if (!Session || !Session->Active || !Frame || !OutIp || !OutIpLen)
        return WINTUN_WG_ERR_INVALID;
    *OutIpLen = 0U;

    if (FrameLen < WINTUN_WG_HDR_SIZE + WINTUN_WG_TAG_SIZE)
        return WINTUN_WG_ERR_BAD_HEADER;
    if (Frame[0] != (uint8_t)WINTUN_WG_MSG_TRANSPORT || Frame[1] != 0U || Frame[2] != 0U || Frame[3] != 0U)
        return WINTUN_WG_ERR_BAD_HEADER;

    RecvIdx = WgLoadLe32(Frame + 4U);
    if (RecvIdx != Session->LocalIndex)
        return WINTUN_WG_ERR_BAD_INDEX;

    CipherLen = FrameLen - WINTUN_WG_HDR_SIZE - WINTUN_WG_TAG_SIZE;
    if (CipherLen > sizeof(PlainPad) || (CipherLen % WINTUN_WG_PAD_ALIGN) != 0U)
        return WINTUN_WG_ERR_BAD_HEADER;

    Counter = WgLoadLe64(Frame + 8U);
    memset(Nonce, 0, 4U);
    WgStoreLe64(Nonce + 4U, Counter);

    if (!WintunChaCha20Poly1305Open(Session->RecvKey,
                                    Nonce,
                                    NULL,
                                    0U,
                                    Frame + WINTUN_WG_HDR_SIZE,
                                    CipherLen,
                                    Frame + WINTUN_WG_HDR_SIZE + CipherLen,
                                    PlainPad))
    {
        Session->AuthFailures++;
        return WINTUN_WG_ERR_AUTH_FAILED;
    }

    if (!WintunReplayCheckAndUpdate(&Session->Replay, Counter))
    {
        Session->ReplayDrops++;
        return WINTUN_WG_ERR_REPLAY;
    }

    if (CipherLen == 0U)
    {
        Session->PacketsOpened++;
        return WINTUN_WG_OK;
    }

    if (CipherLen >= 20U)
    {
        uint8_t Ver = (uint8_t)(PlainPad[0] >> 4);
        if (Ver == 4U)
            IpLen = ((uint32_t)PlainPad[2] << 8) | PlainPad[3];
        else if (Ver == 6U && CipherLen >= 40U)
            IpLen = 40U + (((uint32_t)PlainPad[4] << 8) | PlainPad[5]);
    }
    if (IpLen == 0U || IpLen > CipherLen ||
        WintunValidateIpPacket(PlainPad, IpLen, WINTUN_DEFAULT_MTU, &IpVer) != WINTUN_OK)
    {
        return WINTUN_WG_ERR_BAD_HEADER;
    }
    if (OutCap < IpLen)
        return WINTUN_WG_ERR_BUFFER_SMALL;

    memcpy(OutIp, PlainPad, IpLen);
    *OutIpLen = IpLen;
    Session->PacketsOpened++;
    return WINTUN_WG_OK;
}
