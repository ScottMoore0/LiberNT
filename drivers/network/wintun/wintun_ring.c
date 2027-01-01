/*
 * PROJECT:     LiberNT WireGuard Virtual TUN Adapter (wintun.sys)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room NDIS6 L3 TUN SPSC packet ring buffer and IPv4/IPv6 frame validator
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "wintun_ring.h"

static uint32_t AlignUp4(uint32_t Value)
{
    return (Value + (WINTUN_PACKET_ALIGN - 1U)) & ~(WINTUN_PACKET_ALIGN - 1U);
}

static int IsPowerOfTwo(uint32_t Value)
{
    return (Value != 0U) && ((Value & (Value - 1U)) == 0U);
}

static void RingWriteWrapped(WINTUN_RING *Ring, uint32_t Offset, const uint8_t *Src, uint32_t Len)
{
    uint32_t Mask = Ring->Capacity - 1U;
    uint32_t Pos = Offset & Mask;
    uint32_t First = Ring->Capacity - Pos;

    if (First >= Len)
    {
        memcpy(Ring->Data + Pos, Src, Len);
    }
    else
    {
        memcpy(Ring->Data + Pos, Src, First);
        memcpy(Ring->Data, Src + First, Len - First);
    }
}

static void RingReadWrapped(const WINTUN_RING *Ring, uint32_t Offset, uint8_t *Dst, uint32_t Len)
{
    uint32_t Mask = Ring->Capacity - 1U;
    uint32_t Pos = Offset & Mask;
    uint32_t First = Ring->Capacity - Pos;

    if (First >= Len)
    {
        memcpy(Dst, Ring->Data + Pos, Len);
    }
    else
    {
        memcpy(Dst, Ring->Data + Pos, First);
        memcpy(Dst + First, Ring->Data, Len - First);
    }
}

int WintunValidateIpPacket(const uint8_t *Packet, uint32_t Length, uint32_t Mtu, uint8_t *IpVersionOut)
{
    uint8_t Version;
    uint32_t Limit = (Mtu != 0U && Mtu <= WINTUN_MAX_IP_PACKET_SIZE) ? Mtu : WINTUN_MAX_IP_PACKET_SIZE;

    if (!Packet || Length < 20U || Length > Limit)
        return WINTUN_ERR_BAD_PACKET;

    Version = (uint8_t)(Packet[0] >> 4);
    if (Version == 4U)
    {
        uint32_t Ihl = (uint32_t)(Packet[0] & 0x0FU) * 4U;
        uint32_t TotalLen = ((uint32_t)Packet[2] << 8) | (uint32_t)Packet[3];

        if (Ihl < 20U || TotalLen < Ihl || TotalLen > Length)
            return WINTUN_ERR_BAD_PACKET;
        if (IpVersionOut)
            *IpVersionOut = 4U;
        return WINTUN_OK;
    }
    if (Version == 6U)
    {
        uint32_t PayloadLen;

        if (Length < 40U)
            return WINTUN_ERR_BAD_PACKET;
        PayloadLen = ((uint32_t)Packet[4] << 8) | (uint32_t)Packet[5];
        if (40U + PayloadLen != Length)
            return WINTUN_ERR_BAD_PACKET;
        if (IpVersionOut)
            *IpVersionOut = 6U;
        return WINTUN_OK;
    }
    return WINTUN_ERR_BAD_PACKET;
}

int WintunRingInit(WINTUN_RING *Ring, uint8_t *BackingBuffer, uint32_t Capacity, uint32_t Mtu)
{
    if (!Ring || !BackingBuffer || Capacity < 64U || !IsPowerOfTwo(Capacity))
        return WINTUN_ERR_INVALID;
    if (Mtu < 68U || Mtu > WINTUN_MAX_IP_PACKET_SIZE)
        return WINTUN_ERR_INVALID;

    memset(Ring, 0, sizeof(*Ring));
    Ring->Data = BackingBuffer;
    Ring->Capacity = Capacity;
    Ring->Mtu = Mtu;
    return WINTUN_OK;
}

uint32_t WintunRingUsedBytes(const WINTUN_RING *Ring)
{
    if (!Ring || Ring->Capacity == 0U || Ring->Head >= Ring->Capacity || Ring->Tail >= Ring->Capacity)
        return 0U;
    return (Ring->Tail - Ring->Head) & (Ring->Capacity - 1U);
}

uint32_t WintunRingFreeBytes(const WINTUN_RING *Ring)
{
    uint32_t Used;

    if (!Ring || Ring->Capacity < WINTUN_PACKET_ALIGN || Ring->Head >= Ring->Capacity || Ring->Tail >= Ring->Capacity)
        return 0U;
    Used = WintunRingUsedBytes(Ring);
    /* Keep one 4-byte slot empty to distinguish full from empty */
    return Ring->Capacity - Used - WINTUN_PACKET_ALIGN;
}

int WintunRingEnqueue(WINTUN_RING *Ring, const uint8_t *Packet, uint32_t Length)
{
    uint32_t FrameLen;
    uint32_t Mask;
    uint8_t Hdr[4];
    uint32_t PadLen;
    uint8_t ZeroPad[4] = { 0, 0, 0, 0 };

    if (!Ring || !Ring->Data || Ring->Capacity < 64U)
        return WINTUN_ERR_INVALID;
    if (Ring->Head >= Ring->Capacity || Ring->Tail >= Ring->Capacity ||
        (Ring->Head & 3U) != 0U || (Ring->Tail & 3U) != 0U)
    {
        return WINTUN_ERR_CORRUPT;
    }

    if (WintunValidateIpPacket(Packet, Length, Ring->Mtu, NULL) != WINTUN_OK)
    {
        Ring->Stats.DroppedInvalid++;
        return WINTUN_ERR_BAD_PACKET;
    }

    FrameLen = WINTUN_PACKET_HDR_SIZE + AlignUp4(Length);
    if (FrameLen > WintunRingFreeBytes(Ring))
    {
        Ring->Stats.DroppedFull++;
        return WINTUN_ERR_FULL;
    }

    Hdr[0] = (uint8_t)(Length & 0xFFU);
    Hdr[1] = (uint8_t)((Length >> 8) & 0xFFU);
    Hdr[2] = (uint8_t)((Length >> 16) & 0xFFU);
    Hdr[3] = (uint8_t)((Length >> 24) & 0xFFU);

    Mask = Ring->Capacity - 1U;
    RingWriteWrapped(Ring, Ring->Tail, Hdr, WINTUN_PACKET_HDR_SIZE);
    RingWriteWrapped(Ring, (Ring->Tail + WINTUN_PACKET_HDR_SIZE) & Mask, Packet, Length);

    PadLen = AlignUp4(Length) - Length;
    if (PadLen != 0U)
        RingWriteWrapped(Ring, (Ring->Tail + WINTUN_PACKET_HDR_SIZE + Length) & Mask, ZeroPad, PadLen);

    Ring->Tail = (Ring->Tail + FrameLen) & Mask;
    Ring->Stats.PacketsQueued++;
    Ring->Stats.BytesQueued += Length;
    return WINTUN_OK;
}

int WintunRingDequeue(WINTUN_RING *Ring, uint8_t *OutBuf, uint32_t OutCap, uint32_t *LengthOut)
{
    uint32_t Used;
    uint32_t Mask;
    uint8_t Hdr[4];
    uint32_t PacketLen;
    uint32_t FrameLen;

    if (!Ring || !Ring->Data || !OutBuf || !LengthOut || Ring->Capacity < 64U)
        return WINTUN_ERR_INVALID;
    *LengthOut = 0U;

    if (Ring->Head >= Ring->Capacity || Ring->Tail >= Ring->Capacity ||
        (Ring->Head & 3U) != 0U || (Ring->Tail & 3U) != 0U)
    {
        return WINTUN_ERR_CORRUPT;
    }

    Used = WintunRingUsedBytes(Ring);
    if (Used == 0U)
        return WINTUN_ERR_EMPTY;
    if (Used < WINTUN_PACKET_HDR_SIZE)
        return WINTUN_ERR_CORRUPT;

    RingReadWrapped(Ring, Ring->Head, Hdr, WINTUN_PACKET_HDR_SIZE);
    PacketLen = (uint32_t)Hdr[0] |
                ((uint32_t)Hdr[1] << 8) |
                ((uint32_t)Hdr[2] << 16) |
                ((uint32_t)Hdr[3] << 24);

    if (PacketLen < 20U || PacketLen > Ring->Mtu || PacketLen > WINTUN_MAX_IP_PACKET_SIZE)
        return WINTUN_ERR_CORRUPT;

    FrameLen = WINTUN_PACKET_HDR_SIZE + AlignUp4(PacketLen);
    if (FrameLen > Used)
        return WINTUN_ERR_CORRUPT;
    if (OutCap < PacketLen)
        return WINTUN_ERR_BUFFER_TOO_SMALL;

    Mask = Ring->Capacity - 1U;
    RingReadWrapped(Ring, (Ring->Head + WINTUN_PACKET_HDR_SIZE) & Mask, OutBuf, PacketLen);
    Ring->Head = (Ring->Head + FrameLen) & Mask;
    Ring->Stats.PacketsDequeued++;
    Ring->Stats.BytesDequeued += PacketLen;
    *LengthOut = PacketLen;
    return WINTUN_OK;
}
