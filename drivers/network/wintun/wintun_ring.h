/*
 * PROJECT:     LiberNT WireGuard Virtual TUN Adapter (wintun.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room NDIS6 L3 TUN SPSC packet ring buffer and IPv4/IPv6 frame validator
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef LIBERNT_WINTUN_RING_H
#define LIBERNT_WINTUN_RING_H

#include <stdint.h>
#include <stddef.h>

#define WINTUN_PACKET_ALIGN         4U
#define WINTUN_PACKET_HDR_SIZE      4U
#define WINTUN_MAX_IP_PACKET_SIZE   0xFFFFU
#define WINTUN_DEFAULT_MTU          1420U

#define WINTUN_OK                   0
#define WINTUN_ERR_INVALID          (-1)
#define WINTUN_ERR_FULL             (-2)
#define WINTUN_ERR_EMPTY            (-3)
#define WINTUN_ERR_BUFFER_TOO_SMALL (-4)
#define WINTUN_ERR_CORRUPT          (-5)
#define WINTUN_ERR_BAD_PACKET       (-6)

typedef struct _WINTUN_RING_STATS
{
    uint64_t PacketsQueued;
    uint64_t PacketsDequeued;
    uint64_t BytesQueued;
    uint64_t BytesDequeued;
    uint64_t DroppedFull;
    uint64_t DroppedInvalid;
} WINTUN_RING_STATS;

typedef struct _WINTUN_RING
{
    uint8_t *Data;
    uint32_t Capacity;      /* Must be power of two >= 64 */
    uint32_t Head;          /* Consumer offset in [0, Capacity) */
    uint32_t Tail;          /* Producer offset in [0, Capacity) */
    uint32_t Mtu;
    int      Alertable;
    WINTUN_RING_STATS Stats;
} WINTUN_RING;

int WintunValidateIpPacket(const uint8_t *Packet, uint32_t Length, uint32_t Mtu, uint8_t *IpVersionOut);
int WintunRingInit(WINTUN_RING *Ring, uint8_t *BackingBuffer, uint32_t Capacity, uint32_t Mtu);
uint32_t WintunRingUsedBytes(const WINTUN_RING *Ring);
uint32_t WintunRingFreeBytes(const WINTUN_RING *Ring);
int WintunRingEnqueue(WINTUN_RING *Ring, const uint8_t *Packet, uint32_t Length);
int WintunRingDequeue(WINTUN_RING *Ring, uint8_t *OutBuf, uint32_t OutCap, uint32_t *LengthOut);

#endif /* LIBERNT_WINTUN_RING_H */
