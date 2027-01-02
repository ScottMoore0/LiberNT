/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-FS (FUSE 7.x over virtio) /mnt/c sharing and VirtIO-Net mirrored/NAT ring
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "virtio_fs_net.h"

static uint32_t ReadLe32(const uint8_t *p)
{
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t ReadLe64(const uint8_t *p)
{
    return (uint64_t)ReadLe32(p) | ((uint64_t)ReadLe32(p + 4U) << 32);
}

static void WriteLe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void WriteLe64(uint8_t *p, uint64_t v)
{
    WriteLe32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    WriteLe32(p + 4U, (uint32_t)(v >> 32));
}

static uint16_t ReadBe16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int IsSafeSingleName(const char *Name, size_t Len)
{
    size_t i;
    if (!Name || Len == 0U || Len >= VIRTIO_FS_MAX_NAME)
        return 0;
    if ((Len == 1U && Name[0] == '.') || (Len == 2U && Name[0] == '.' && Name[1] == '.'))
        return 0;
    for (i = 0; i < Len; ++i)
    {
        char c = Name[i];
        if (c == '\0' || c == '/' || c == '\\')
            return 0;
    }
    return 1;
}

static VIRTIO_FS_NODE *FindNodeById(VIRTIO_FS_SERVER *Srv, uint64_t NodeId)
{
    uint32_t i;
    for (i = 0; i < VIRTIO_FS_MAX_NODES; ++i)
    {
        if (Srv->Nodes[i].InUse && Srv->Nodes[i].NodeId == NodeId)
            return &Srv->Nodes[i];
    }
    return NULL;
}

static VIRTIO_FS_NODE *FindNodeByName(VIRTIO_FS_SERVER *Srv, const char *Name)
{
    uint32_t i;
    for (i = 0; i < VIRTIO_FS_MAX_NODES; ++i)
    {
        if (Srv->Nodes[i].InUse && !Srv->Nodes[i].IsDir && strcmp(Srv->Nodes[i].Name, Name) == 0)
            return &Srv->Nodes[i];
    }
    return NULL;
}

static size_t WriteFuseResp(uint8_t *Resp, size_t RespCap, uint64_t Unique, int32_t Error,
                            const uint8_t *Body, size_t BodyLen)
{
    size_t Total = 16U + BodyLen;
    if (!Resp || RespCap < Total)
        return 0;
    WriteLe32(Resp + 0U, (uint32_t)Total);
    WriteLe32(Resp + 4U, (uint32_t)Error);
    WriteLe64(Resp + 8U, Unique);
    if (Body && BodyLen > 0U)
        memcpy(Resp + 16U, Body, BodyLen);
    return Total;
}

void LntVmVirtioFsInit(VIRTIO_FS_SERVER *Srv, const char *Tag)
{
    size_t Len;
    if (!Srv)
        return;
    memset(Srv, 0, sizeof(*Srv));
    if (Tag)
    {
        Len = strlen(Tag);
        if (Len >= sizeof(Srv->Tag))
            Len = sizeof(Srv->Tag) - 1U;
        memcpy(Srv->Tag, Tag, Len);
    }
    Srv->Nodes[0].InUse = 1U;
    Srv->Nodes[0].IsDir = 1U;
    Srv->Nodes[0].NodeId = FUSE_ROOT_ID;
    Srv->Nodes[0].Mode = 0040755U;
    Srv->Nodes[0].Name[0] = '/';
    Srv->NextNodeId = 2ULL;
    Srv->NextHandleId = 1ULL;
}

int LntVmVirtioFsSeedFile(VIRTIO_FS_SERVER *Srv, const char *Name, const uint8_t *Data, uint32_t Size)
{
    uint32_t i;
    size_t NameLen;

    if (!Srv || !Name || Size > VIRTIO_FS_MAX_FILE_SIZE)
        return 0;
    NameLen = strlen(Name);
    if (!IsSafeSingleName(Name, NameLen) || FindNodeByName(Srv, Name) != NULL)
        return 0;

    for (i = 0; i < VIRTIO_FS_MAX_NODES; ++i)
    {
        if (!Srv->Nodes[i].InUse)
        {
            Srv->Nodes[i].InUse = 1U;
            Srv->Nodes[i].IsDir = 0U;
            Srv->Nodes[i].NodeId = Srv->NextNodeId++;
            Srv->Nodes[i].Mode = 0100644U;
            Srv->Nodes[i].Size = Size;
            memcpy(Srv->Nodes[i].Name, Name, NameLen + 1U);
            if (Data && Size > 0U)
                memcpy(Srv->Nodes[i].Data, Data, Size);
            return 1;
        }
    }
    return 0;
}

size_t LntVmVirtioFsDispatch(VIRTIO_FS_SERVER *Srv,
                             const uint8_t *Req, size_t ReqLen,
                             uint8_t *Resp, size_t RespCap)
{
    uint32_t InLen, Opcode;
    uint64_t Unique, NodeId;
    const uint8_t *Payload;
    size_t PayloadLen;

    if (!Srv || !Req || !Resp || ReqLen < 40U || RespCap < 16U)
        return 0;

    InLen = ReadLe32(Req + 0U);
    Opcode = ReadLe32(Req + 4U);
    Unique = ReadLe64(Req + 8U);
    NodeId = ReadLe64(Req + 16U);

    if (InLen < 40U || (size_t)InLen > ReqLen)
        return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);

    Payload = Req + 40U;
    PayloadLen = (size_t)InLen - 40U;

    if (Opcode == FUSE_INIT)
    {
        uint32_t Major, Minor;
        uint8_t Body[16];
        if (PayloadLen < 8U)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        Major = ReadLe32(Payload + 0U);
        Minor = ReadLe32(Payload + 4U);
        if (Major != FUSE_KERNEL_MAJOR)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        Srv->Initialized = 1U;
        Srv->NegotiatedMinor = (Minor < FUSE_KERNEL_MINOR) ? Minor : FUSE_KERNEL_MINOR;
        memset(Body, 0, sizeof(Body));
        WriteLe32(Body + 0U, FUSE_KERNEL_MAJOR);
        WriteLe32(Body + 4U, Srv->NegotiatedMinor);
        WriteLe32(Body + 8U, VIRTIO_FS_MAX_FILE_SIZE);
        return WriteFuseResp(Resp, RespCap, Unique, 0, Body, sizeof(Body));
    }

    if (!Srv->Initialized)
        return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EACCES, NULL, 0U);

    if (Opcode == FUSE_LOOKUP)
    {
        char Name[VIRTIO_FS_MAX_NAME];
        size_t NameLen = 0;
        VIRTIO_FS_NODE *Node;
        uint8_t Body[24];

        if (NodeId != FUSE_ROOT_ID || PayloadLen == 0U)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        while (NameLen < PayloadLen && Payload[NameLen] != '\0')
            NameLen++;
        if (NameLen == PayloadLen || !IsSafeSingleName((const char *)Payload, NameLen))
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EACCES, NULL, 0U);

        memcpy(Name, Payload, NameLen);
        Name[NameLen] = '\0';
        Node = FindNodeByName(Srv, Name);
        if (!Node)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOENT, NULL, 0U);

        memset(Body, 0, sizeof(Body));
        WriteLe64(Body + 0U, Node->NodeId);
        WriteLe32(Body + 8U, Node->Size);
        WriteLe32(Body + 12U, Node->Mode);
        return WriteFuseResp(Resp, RespCap, Unique, 0, Body, sizeof(Body));
    }

    if (Opcode == FUSE_GETATTR)
    {
        VIRTIO_FS_NODE *Node = FindNodeById(Srv, NodeId);
        uint8_t Body[16];
        if (!Node)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOENT, NULL, 0U);
        WriteLe64(Body + 0U, Node->NodeId);
        WriteLe32(Body + 8U, Node->Size);
        WriteLe32(Body + 12U, Node->Mode);
        return WriteFuseResp(Resp, RespCap, Unique, 0, Body, sizeof(Body));
    }

    if (Opcode == FUSE_OPEN)
    {
        VIRTIO_FS_NODE *Node = FindNodeById(Srv, NodeId);
        uint32_t i;
        uint8_t Body[16];
        if (!Node || Node->IsDir)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOENT, NULL, 0U);
        for (i = 0; i < VIRTIO_FS_MAX_HANDLES; ++i)
        {
            if (!Srv->Handles[i].InUse)
            {
                Srv->Handles[i].InUse = 1U;
                Srv->Handles[i].HandleId = Srv->NextHandleId++;
                Srv->Handles[i].NodeId = NodeId;
                WriteLe64(Body + 0U, Srv->Handles[i].HandleId);
                WriteLe32(Body + 8U, 0U);
                WriteLe32(Body + 12U, 0U);
                return WriteFuseResp(Resp, RespCap, Unique, 0, Body, sizeof(Body));
            }
        }
        return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOSPC, NULL, 0U);
    }

    if (Opcode == FUSE_READ)
    {
        VIRTIO_FS_NODE *Node = FindNodeById(Srv, NodeId);
        uint64_t Offset;
        uint32_t Size, Avail;
        if (!Node || Node->IsDir || PayloadLen < 20U)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        Offset = ReadLe64(Payload + 8U);
        Size = ReadLe32(Payload + 16U);
        if (Offset >= (uint64_t)Node->Size)
            return WriteFuseResp(Resp, RespCap, Unique, 0, NULL, 0U);
        Avail = Node->Size - (uint32_t)Offset;
        if (Size > Avail)
            Size = Avail;
        return WriteFuseResp(Resp, RespCap, Unique, 0, Node->Data + Offset, Size);
    }

    if (Opcode == FUSE_WRITE)
    {
        VIRTIO_FS_NODE *Node = FindNodeById(Srv, NodeId);
        uint64_t Offset;
        uint32_t Size;
        uint8_t Body[8];
        if (!Node || Node->IsDir || PayloadLen < 20U)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        Offset = ReadLe64(Payload + 8U);
        Size = ReadLe32(Payload + 16U);
        if (PayloadLen - 20U < (size_t)Size)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        if (Offset > VIRTIO_FS_MAX_FILE_SIZE || Size > VIRTIO_FS_MAX_FILE_SIZE - Offset)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOSPC, NULL, 0U);
        if (Size > 0U)
            memcpy(Node->Data + Offset, Payload + 20U, Size);
        if ((uint32_t)(Offset + Size) > Node->Size)
            Node->Size = (uint32_t)(Offset + Size);
        WriteLe32(Body + 0U, Size);
        WriteLe32(Body + 4U, 0U);
        return WriteFuseResp(Resp, RespCap, Unique, 0, Body, sizeof(Body));
    }

    if (Opcode == FUSE_RELEASE)
    {
        uint64_t Fh;
        uint32_t i;
        if (PayloadLen < 8U)
            return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_EINVAL, NULL, 0U);
        Fh = ReadLe64(Payload);
        for (i = 0; i < VIRTIO_FS_MAX_HANDLES; ++i)
        {
            if (Srv->Handles[i].InUse && Srv->Handles[i].HandleId == Fh)
            {
                memset(&Srv->Handles[i], 0, sizeof(Srv->Handles[i]));
                return WriteFuseResp(Resp, RespCap, Unique, 0, NULL, 0U);
            }
        }
        return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOENT, NULL, 0U);
    }

    if (Opcode == FUSE_DESTROY)
    {
        Srv->Initialized = 0U;
        return WriteFuseResp(Resp, RespCap, Unique, 0, NULL, 0U);
    }

    return WriteFuseResp(Resp, RespCap, Unique, FUSE_ERR_ENOSYS, NULL, 0U);
}

static int ValidateNetPacket(const VIRTIO_NET_DEV *Net, const uint8_t *Packet, size_t PacketLen)
{
    uint16_t EtherType;
    size_t EthLen;

    if (!Net || !Packet)
        return 0;
    if (PacketLen < VIRTIO_NET_HDR_SIZE + VIRTIO_NET_ETH_HDR_SIZE)
        return 0;
    EthLen = PacketLen - VIRTIO_NET_HDR_SIZE;
    if (EthLen > VIRTIO_NET_ETH_HDR_SIZE + Net->Mtu)
        return 0;

    EtherType = ReadBe16(Packet + VIRTIO_NET_HDR_SIZE + 12U);
    if (EtherType == 0x0800U)
    {
        /* IPv4: require minimum 20-byte header with version == 4 and IHL >= 5 */
        if (EthLen < VIRTIO_NET_ETH_HDR_SIZE + 20U)
            return 0;
        if ((Packet[VIRTIO_NET_HDR_SIZE + 14U] >> 4) != 4U ||
            (Packet[VIRTIO_NET_HDR_SIZE + 14U] & 0x0FU) < 5U)
        {
            return 0;
        }
    }
    else if (EtherType == 0x0806U)
    {
        /* ARP: require 28-byte payload */
        if (EthLen < VIRTIO_NET_ETH_HDR_SIZE + 28U)
            return 0;
    }
    else if (EtherType == 0x86DDU)
    {
        /* IPv6: require 40-byte header with version == 6 */
        if (EthLen < VIRTIO_NET_ETH_HDR_SIZE + 40U ||
            (Packet[VIRTIO_NET_HDR_SIZE + 14U] >> 4) != 6U)
        {
            return 0;
        }
    }
    else
    {
        return 0;
    }
    return 1;
}

void LntVmVirtioNetInit(VIRTIO_NET_DEV *Net, uint32_t Mode,
                        const uint8_t GuestMac[6], uint32_t GuestIpv4Be, uint32_t HostIpv4Be)
{
    if (!Net)
        return;
    memset(Net, 0, sizeof(*Net));
    Net->Mode = (Mode == VIRTIO_NET_MODE_MIRRORED) ? VIRTIO_NET_MODE_MIRRORED : VIRTIO_NET_MODE_NAT;
    Net->Mtu = VIRTIO_NET_MTU;
    if (GuestMac)
        memcpy(Net->GuestMac, GuestMac, 6U);
    Net->HostMac[0] = 0x52U; Net->HostMac[1] = 0x54U; Net->HostMac[2] = 0x00U;
    Net->HostMac[3] = 0x12U; Net->HostMac[4] = 0x34U; Net->HostMac[5] = 0x01U;
    Net->GuestIpv4Be = GuestIpv4Be;
    Net->HostIpv4Be = HostIpv4Be;
}

int LntVmVirtioNetTxEnqueue(VIRTIO_NET_DEV *Net, const uint8_t *Packet, size_t PacketLen)
{
    VIRTIO_NET_SLOT *Slot;

    if (!Net)
        return 0;
    if (!ValidateNetPacket(Net, Packet, PacketLen) || Net->TxCount >= VIRTIO_NET_RING_SLOTS)
    {
        Net->DroppedFrames++;
        return 0;
    }

    Slot = &Net->TxRing[Net->TxTail];
    memcpy(Slot->Frame, Packet, PacketLen);
    Slot->Length = (uint32_t)PacketLen;

    /* In NAT mode, rewrite guest IPv4 source address to host IPv4 address */
    if (Net->Mode == VIRTIO_NET_MODE_NAT &&
        ReadBe16(Slot->Frame + VIRTIO_NET_HDR_SIZE + 12U) == 0x0800U)
    {
        uint8_t *SrcIp = Slot->Frame + VIRTIO_NET_HDR_SIZE + 14U + 12U;
        SrcIp[0] = (uint8_t)(Net->HostIpv4Be >> 24);
        SrcIp[1] = (uint8_t)((Net->HostIpv4Be >> 16) & 0xFFU);
        SrcIp[2] = (uint8_t)((Net->HostIpv4Be >> 8) & 0xFFU);
        SrcIp[3] = (uint8_t)(Net->HostIpv4Be & 0xFFU);
    }

    Net->TxTail = (Net->TxTail + 1U) % VIRTIO_NET_RING_SLOTS;
    Net->TxCount++;
    Net->TxPackets++;
    return 1;
}

int LntVmVirtioNetTxDequeue(VIRTIO_NET_DEV *Net, uint8_t *OutBuf, size_t OutCap, size_t *OutLen)
{
    VIRTIO_NET_SLOT *Slot;
    if (!Net || !OutBuf || !OutLen || Net->TxCount == 0U)
        return 0;
    Slot = &Net->TxRing[Net->TxHead];
    if (OutCap < Slot->Length)
        return 0;
    memcpy(OutBuf, Slot->Frame, Slot->Length);
    *OutLen = Slot->Length;
    Net->TxHead = (Net->TxHead + 1U) % VIRTIO_NET_RING_SLOTS;
    Net->TxCount--;
    return 1;
}

int LntVmVirtioNetRxInject(VIRTIO_NET_DEV *Net, const uint8_t *Packet, size_t PacketLen)
{
    VIRTIO_NET_SLOT *Slot;

    if (!Net)
        return 0;
    if (!ValidateNetPacket(Net, Packet, PacketLen) || Net->RxCount >= VIRTIO_NET_RING_SLOTS)
    {
        Net->DroppedFrames++;
        return 0;
    }

    Slot = &Net->RxRing[Net->RxTail];
    memcpy(Slot->Frame, Packet, PacketLen);
    Slot->Length = (uint32_t)PacketLen;
    Net->RxTail = (Net->RxTail + 1U) % VIRTIO_NET_RING_SLOTS;
    Net->RxCount++;
    Net->RxPackets++;
    return 1;
}

int LntVmVirtioNetRxDequeue(VIRTIO_NET_DEV *Net, uint8_t *OutBuf, size_t OutCap, size_t *OutLen)
{
    VIRTIO_NET_SLOT *Slot;
    if (!Net || !OutBuf || !OutLen || Net->RxCount == 0U)
        return 0;
    Slot = &Net->RxRing[Net->RxHead];
    if (OutCap < Slot->Length)
        return 0;
    memcpy(OutBuf, Slot->Frame, Slot->Length);
    *OutLen = Slot->Length;
    Net->RxHead = (Net->RxHead + 1U) % VIRTIO_NET_RING_SLOTS;
    Net->RxCount--;
    return 1;
}
