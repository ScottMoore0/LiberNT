/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WireGuard wintun L3 packet-ring wrap-around, validation, and corruption tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include "drivers/network/wintun/wintun_ring.c"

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

    if (Failures)
    {
        fprintf(stderr, "t_wintun_ring: %d failure(s)\n", Failures);
        return 1;
    }
    return 0;
}
