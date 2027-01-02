/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WireGuard wintun L3 packet-ring wrap-around, validation, and corruption tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "drivers/network/wintun/wintun_ring.c"
#include "drivers/network/wintun/wintun_wg.c"

static int Failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        Failures++; \
    } \
} while (0)

static void MakeIpv4Packet(uint8_t *Buf, uint32_t TotalLen, uint8_t Seed)
{
    uint32_t i;
    memset(Buf, 0, TotalLen);
    Buf[0] = 0x45U;
    Buf[2] = (uint8_t)(TotalLen >> 8);
    Buf[3] = (uint8_t)(TotalLen & 0xFFU);
    Buf[8] = 64U;
    Buf[9] = 17U;
    for (i = 20U; i < TotalLen; ++i)
        Buf[i] = (uint8_t)(Seed + i);
}

static void MakeIpv6Packet(uint8_t *Buf, uint32_t PayloadLen, uint8_t Seed)
{
    uint32_t i;
    memset(Buf, 0, 40U + PayloadLen);
    Buf[0] = 0x60U;
    Buf[4] = (uint8_t)(PayloadLen >> 8);
    Buf[5] = (uint8_t)(PayloadLen & 0xFFU);
    Buf[6] = 17U;
    Buf[7] = 64U;
    for (i = 40U; i < 40U + PayloadLen; ++i)
        Buf[i] = (uint8_t)(Seed + i);
}

int main(void)
{
    uint8_t Backing[128];
    uint8_t PktA[64];
    uint8_t PktB[64];
    uint8_t Out[64];
    WINTUN_RING Ring;
    uint32_t OutLen = 0U;
    uint8_t IpVer = 0U;
    int Round;

    /* 1. Init validation: non-power-of-two capacity and invalid MTU rejected */
    CHECK(WintunRingInit(&Ring, Backing, 100U, WINTUN_DEFAULT_MTU) == WINTUN_ERR_INVALID);
    CHECK(WintunRingInit(&Ring, Backing, 32U, WINTUN_DEFAULT_MTU) == WINTUN_ERR_INVALID);
    CHECK(WintunRingInit(&Ring, Backing, 128U, 16U) == WINTUN_ERR_INVALID);
    CHECK(WintunRingInit(&Ring, Backing, 128U, WINTUN_DEFAULT_MTU) == WINTUN_OK);
    CHECK(WintunRingUsedBytes(&Ring) == 0U && WintunRingFreeBytes(&Ring) == 124U);
    CHECK(WintunRingDequeue(&Ring, Out, sizeof(Out), &OutLen) == WINTUN_ERR_EMPTY);

    /* 2. IPv4 and IPv6 validation (including bad version, truncated, and MTU oversize) */
    MakeIpv4Packet(PktA, 29U, 0x10U); /* Non-4-byte-aligned length tests zero padding */
    CHECK(WintunValidateIpPacket(PktA, 29U, 1420U, &IpVer) == WINTUN_OK && IpVer == 4U);
    MakeIpv6Packet(PktB, 17U, 0x40U); /* 40 + 17 = 57 bytes */
    CHECK(WintunValidateIpPacket(PktB, 57U, 1420U, &IpVer) == WINTUN_OK && IpVer == 6U);

    /* Bad IPv6 PayloadLength mismatch rejected */
    PktB[5] = 18U;
    CHECK(WintunValidateIpPacket(PktB, 57U, 1420U, &IpVer) == WINTUN_ERR_BAD_PACKET);
    CHECK(WintunRingEnqueue(&Ring, PktB, 57U) == WINTUN_ERR_BAD_PACKET);
    CHECK(Ring.Stats.DroppedInvalid == 1U);
    PktB[5] = 17U;

    /* Bad version (IPv5) rejected */
    PktA[0] = 0x55U;
    CHECK(WintunValidateIpPacket(PktA, 29U, 1420U, &IpVer) == WINTUN_ERR_BAD_PACKET);
    PktA[0] = 0x45U;

    /* 3. Multi-round wrap-around across 128-byte ring boundary */
    for (Round = 0; Round < 25; ++Round)
    {
        MakeIpv4Packet(PktA, 29U, (uint8_t)Round);
        MakeIpv6Packet(PktB, 17U, (uint8_t)(Round + 100));

        CHECK(WintunRingEnqueue(&Ring, PktA, 29U) == WINTUN_OK); /* 4 + 32 = 36 bytes */
        CHECK(WintunRingEnqueue(&Ring, PktB, 57U) == WINTUN_OK); /* 4 + 60 = 64 bytes; total 100 */
        /* Third packet (36 bytes) exceeds remaining 24 bytes -> FULL */
        CHECK(WintunRingEnqueue(&Ring, PktA, 29U) == WINTUN_ERR_FULL);

        /* Too-small output buffer leaves ring state untouched */
        CHECK(WintunRingDequeue(&Ring, Out, 28U, &OutLen) == WINTUN_ERR_BUFFER_TOO_SMALL);

        CHECK(WintunRingDequeue(&Ring, Out, sizeof(Out), &OutLen) == WINTUN_OK);
        CHECK(OutLen == 29U && memcmp(Out, PktA, 29U) == 0);

        CHECK(WintunRingDequeue(&Ring, Out, sizeof(Out), &OutLen) == WINTUN_OK);
        CHECK(OutLen == 57U && memcmp(Out, PktB, 57U) == 0);
        CHECK(WintunRingUsedBytes(&Ring) == 0U);
    }
    CHECK(Ring.Stats.PacketsQueued == 50ULL && Ring.Stats.PacketsDequeued == 50ULL);
    CHECK(Ring.Stats.DroppedFull == 25ULL);

    /* 4. Corrupt ring header / unaligned Head or oversized stored packet size rejected safely */
    CHECK(WintunRingEnqueue(&Ring, PktA, 29U) == WINTUN_OK);
    Backing[Ring.Head] = 0xFFU; /* Corrupt stored packet length to > Used */
    Backing[(Ring.Head + 1U) & 127U] = 0x04U;
    CHECK(WintunRingDequeue(&Ring, Out, sizeof(Out), &OutLen) == WINTUN_ERR_CORRUPT);

    Ring.Head = 3U; /* Unaligned head */
    CHECK(WintunRingEnqueue(&Ring, PktA, 29U) == WINTUN_ERR_CORRUPT);
    CHECK(WintunRingDequeue(&Ring, Out, sizeof(Out), &OutLen) == WINTUN_ERR_CORRUPT);


    {
        static const uint8_t RfcKey[32] = {
            0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f,
            0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0x9b,0x9c,0x9d,0x9e,0x9f
        };
        static const uint8_t RfcNonce[12] = {
            0x07,0x00,0x00,0x00,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47
        };
        static const uint8_t RfcAad[12] = {
            0x50,0x51,0x52,0x53,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7
        };
        static const uint8_t RfcPlain[114] =
            "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
        static const uint8_t RfcExpectedTag[16] = {
            0x1a,0xe1,0x0b,0x59,0x4f,0x09,0xe2,0x6a,0x7e,0x90,0x2e,0xcb,0xd0,0x60,0x06,0x91
        };
        uint8_t Cipher[114];
        uint8_t Decrypted[114];
        uint8_t Tag[16];

        WintunChaCha20Poly1305Seal(RfcKey, RfcNonce, RfcAad, sizeof(RfcAad), RfcPlain, sizeof(RfcPlain), Cipher, Tag);
        CHECK(memcmp(Tag, RfcExpectedTag, 16U) == 0);
        CHECK(WintunChaCha20Poly1305Open(RfcKey, RfcNonce, RfcAad, sizeof(RfcAad), Cipher, sizeof(Cipher), Tag, Decrypted) == 1);
        CHECK(memcmp(Decrypted, RfcPlain, sizeof(RfcPlain)) == 0);
        Tag[15] ^= 0x01U;
        CHECK(WintunChaCha20Poly1305Open(RfcKey, RfcNonce, RfcAad, sizeof(RfcAad), Cipher, sizeof(Cipher), Tag, Decrypted) == 0);
    }

    {
        WINTUN_WG_SESSION_CONFIG CfgA, CfgB;
        WINTUN_WG_SESSION SessA, SessB;
        uint8_t Pkt[128];
        uint8_t Frame[2048];
        uint8_t DecIp[2048];
        uint32_t FrameLen = 0U, DecLen = 0U;
        uint8_t KeyAB[32], KeyBA[32];
        size_t k;

        for (k = 0; k < 32U; ++k)
        {
            KeyAB[k] = (uint8_t)(0x10U + k);
            KeyBA[k] = (uint8_t)(0x50U + k);
        }

        memset(&CfgA, 0, sizeof(CfgA));
        CfgA.LocalIndex = 0x11223344U;
        CfgA.RemoteIndex = 0x55667788U;
        memcpy(CfgA.SendKey, KeyAB, 32U);
        memcpy(CfgA.RecvKey, KeyBA, 32U);

        memset(&CfgB, 0, sizeof(CfgB));
        CfgB.LocalIndex = 0x55667788U;
        CfgB.RemoteIndex = 0x11223344U;
        memcpy(CfgB.SendKey, KeyBA, 32U);
        memcpy(CfgB.RecvKey, KeyAB, 32U);

        CHECK(WintunWgSessionInit(&SessA, &CfgA) == WINTUN_WG_OK);
        CHECK(WintunWgSessionInit(&SessB, &CfgB) == WINTUN_WG_OK);
        CfgA.LocalIndex = 0U;
        CHECK(WintunWgSessionInit(&SessA, &CfgA) == WINTUN_WG_ERR_INVALID);
        CfgA.LocalIndex = 0x11223344U;
        CHECK(WintunWgSessionInit(&SessA, &CfgA) == WINTUN_WG_OK);

        MakeIpv4Packet(Pkt, 77U, 0x33U);
        CHECK(WintunWgSealTransport(&SessA, Pkt, 77U, Frame, sizeof(Frame), &FrameLen) == WINTUN_WG_OK);
        CHECK(Frame[0] == WINTUN_WG_MSG_TRANSPORT && FrameLen == 16U + 80U + 16U);

        CHECK(WintunWgOpenTransport(&SessB, Frame, FrameLen, DecIp, sizeof(DecIp), &DecLen) == WINTUN_WG_OK);
        CHECK(DecLen == 77U && memcmp(DecIp, Pkt, 77U) == 0);

        CHECK(WintunWgOpenTransport(&SessB, Frame, FrameLen, DecIp, sizeof(DecIp), &DecLen) == WINTUN_WG_ERR_REPLAY);
        CHECK(SessB.ReplayDrops == 1ULL);

        CHECK(WintunWgSealTransport(&SessA, Pkt, 77U, Frame, sizeof(Frame), &FrameLen) == WINTUN_WG_OK);
        CHECK(WintunWgOpenTransport(&SessB, Frame, FrameLen, DecIp, sizeof(DecIp), &DecLen) == WINTUN_WG_OK);

        Frame[FrameLen - 1U] ^= 0x80U;
        CHECK(WintunWgOpenTransport(&SessB, Frame, FrameLen, DecIp, sizeof(DecIp), &DecLen) == WINTUN_WG_ERR_AUTH_FAILED);
        CHECK(SessB.AuthFailures == 1ULL);
        Frame[FrameLen - 1U] ^= 0x80U;

        Frame[4] ^= 0x01U;
        CHECK(WintunWgOpenTransport(&SessB, Frame, FrameLen, DecIp, sizeof(DecIp), &DecLen) == WINTUN_WG_ERR_BAD_INDEX);

        {
            WINTUN_REPLAY_WINDOW Win;
            WintunReplayInit(&Win);
            CHECK(WintunReplayCheckAndUpdate(&Win, 100ULL) == 1);
            CHECK(WintunReplayCheckAndUpdate(&Win, 100ULL) == 0);
            CHECK(WintunReplayCheckAndUpdate(&Win, 90ULL) == 1);
            CHECK(WintunReplayCheckAndUpdate(&Win, 90ULL) == 0);
            CHECK(WintunReplayCheckAndUpdate(&Win, 36ULL) == 0);
            CHECK(WintunReplayCheckAndUpdate(&Win, 37ULL) == 1);
            CHECK(WintunReplayCheckAndUpdate(&Win, 200ULL) == 1);
            CHECK(WintunReplayCheckAndUpdate(&Win, 100ULL) == 0);
        }
    }

    if (Failures)
    {
        fprintf(stderr, "t_wintun_ring: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
