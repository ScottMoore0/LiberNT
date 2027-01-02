/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-FS (FUSE 7.x over virtio) /mnt/c sharing and VirtIO-Net mirrored/NAT ring
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVM_VIRTIO_FS_NET_H_
#define _LNTVM_VIRTIO_FS_NET_H_

#include <stdint.h>
#include <stddef.h>

/* OASIS VirtIO 1.2 device IDs */
#define VIRTIO_ID_NET                   1U
#define VIRTIO_ID_FS                    26U

/* Linux FUSE 7.x opcodes */
#define FUSE_LOOKUP                     1U
#define FUSE_GETATTR                    3U
#define FUSE_OPEN                       14U
#define FUSE_READ                       15U
#define FUSE_WRITE                      16U
#define FUSE_RELEASE                    18U
#define FUSE_INIT                       26U
#define FUSE_CREATE                     35U
#define FUSE_DESTROY                    38U

#define FUSE_ROOT_ID                    1ULL
#define FUSE_KERNEL_MAJOR               7U
#define FUSE_KERNEL_MINOR               31U

#define FUSE_ERR_ENOENT                 (-2)
#define FUSE_ERR_EACCES                 (-13)
#define FUSE_ERR_EEXIST                 (-17)
#define FUSE_ERR_EINVAL                 (-22)
#define FUSE_ERR_ENOSPC                 (-28)
#define FUSE_ERR_ENOSYS                 (-38)

#define VIRTIO_FS_MAX_NODES             32U
#define VIRTIO_FS_MAX_HANDLES           32U
#define VIRTIO_FS_MAX_NAME              64U
#define VIRTIO_FS_MAX_FILE_SIZE         2048U

/* VirtIO-Net ring parameters */
#define VIRTIO_NET_HDR_SIZE             12U
#define VIRTIO_NET_ETH_HDR_SIZE         14U
#define VIRTIO_NET_MTU                  1500U
#define VIRTIO_NET_MAX_FRAME            (VIRTIO_NET_ETH_HDR_SIZE + VIRTIO_NET_MTU)
#define VIRTIO_NET_RING_SLOTS           16U
#define VIRTIO_NET_MODE_NAT             0U
#define VIRTIO_NET_MODE_MIRRORED        1U

typedef struct _FUSE_IN_HDR
{
    uint32_t Len;
    uint32_t Opcode;
    uint64_t Unique;
    uint64_t NodeId;
    uint32_t Uid;
    uint32_t Gid;
    uint32_t Pid;
    uint32_t Padding;
} FUSE_IN_HDR;

typedef struct _FUSE_OUT_HDR
{
    uint32_t Len;
    int32_t  Error;
    uint64_t Unique;
} FUSE_OUT_HDR;

typedef struct _VIRTIO_FS_NODE
{
    uint32_t InUse;
    uint32_t IsDir;
    uint64_t NodeId;
    uint32_t Size;
    uint32_t Mode;
    char     Name[VIRTIO_FS_MAX_NAME];
    uint8_t  Data[VIRTIO_FS_MAX_FILE_SIZE];
} VIRTIO_FS_NODE;

typedef struct _VIRTIO_FS_HANDLE
{
    uint32_t InUse;
    uint32_t Flags;
    uint64_t HandleId;
    uint64_t NodeId;
} VIRTIO_FS_HANDLE;

typedef struct _VIRTIO_FS_SERVER
{
    uint32_t Initialized;
    uint32_t NegotiatedMinor;
    uint64_t NextNodeId;
    uint64_t NextHandleId;
    char     Tag[36];
    VIRTIO_FS_NODE Nodes[VIRTIO_FS_MAX_NODES];
    VIRTIO_FS_HANDLE Handles[VIRTIO_FS_MAX_HANDLES];
} VIRTIO_FS_SERVER;

typedef struct _VIRTIO_NET_SLOT
{
    uint32_t Length;
    uint8_t  Frame[VIRTIO_NET_HDR_SIZE + VIRTIO_NET_MAX_FRAME];
} VIRTIO_NET_SLOT;

typedef struct _VIRTIO_NET_DEV
{
    uint32_t Mode;
    uint32_t Mtu;
    uint8_t  GuestMac[6];
    uint8_t  HostMac[6];
    uint32_t GuestIpv4Be;
    uint32_t HostIpv4Be;
    uint32_t TxHead;
    uint32_t TxTail;
    uint32_t TxCount;
    uint32_t RxHead;
    uint32_t RxTail;
    uint32_t RxCount;
    uint64_t TxPackets;
    uint64_t RxPackets;
    uint64_t DroppedFrames;
    VIRTIO_NET_SLOT TxRing[VIRTIO_NET_RING_SLOTS];
    VIRTIO_NET_SLOT RxRing[VIRTIO_NET_RING_SLOTS];
} VIRTIO_NET_DEV;

void LntVmVirtioFsInit(VIRTIO_FS_SERVER *Srv, const char *Tag);
int LntVmVirtioFsSeedFile(VIRTIO_FS_SERVER *Srv, const char *Name, const uint8_t *Data, uint32_t Size);
size_t LntVmVirtioFsDispatch(VIRTIO_FS_SERVER *Srv,
                             const uint8_t *Req, size_t ReqLen,
                             uint8_t *Resp, size_t RespCap);

void LntVmVirtioNetInit(VIRTIO_NET_DEV *Net, uint32_t Mode,
                        const uint8_t GuestMac[6], uint32_t GuestIpv4Be, uint32_t HostIpv4Be);
int LntVmVirtioNetTxEnqueue(VIRTIO_NET_DEV *Net, const uint8_t *Packet, size_t PacketLen);
int LntVmVirtioNetTxDequeue(VIRTIO_NET_DEV *Net, uint8_t *OutBuf, size_t OutCap, size_t *OutLen);
int LntVmVirtioNetRxInject(VIRTIO_NET_DEV *Net, const uint8_t *Packet, size_t PacketLen);
int LntVmVirtioNetRxDequeue(VIRTIO_NET_DEV *Net, uint8_t *OutBuf, size_t OutCap, size_t *OutLen);

#endif /* _LNTVM_VIRTIO_FS_NET_H_ */
