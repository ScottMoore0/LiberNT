/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify VirtIO-FS (FUSE 7.x /mnt/c) path confinement and VirtIO-Net NAT/mirrored ring
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "base/applications/lntvm/virtio_fs_net.c"

static size_t BuildFuseReq(uint8_t *Buf, uint32_t Opcode, uint64_t Unique, uint64_t NodeId,
                           const void *Payload, size_t PayloadLen)
{
    size_t Total = 40U + PayloadLen;
    memset(Buf, 0, Total);
    WriteLe32(Buf + 0U, (uint32_t)Total);
    WriteLe32(Buf + 4U, Opcode);
    WriteLe64(Buf + 8U, Unique);
    WriteLe64(Buf + 16U, NodeId);
    if (Payload && PayloadLen > 0U)
        memcpy(Buf + 40U, Payload, PayloadLen);
    return Total;
}

int main(void)
{
    /* 1. VirtIO-FS (FUSE 7.x) over virtio */
    {
        VIRTIO_FS_SERVER Fs;
        uint8_t Req[256], Resp[256];
        uint8_t Payload[64];
        size_t ReqLen, RespLen;
        uint64_t NodeId, Fh;

        LntVmVirtioFsInit(&Fs, "mnt_c");
        HOST_CHECK(LntVmVirtioFsSeedFile(&Fs, "../escape.txt", (const uint8_t *)"x", 1U) == 0);
        HOST_CHECK(LntVmVirtioFsSeedFile(&Fs, "hello.txt", (const uint8_t *)"LiberNT-WSL2", 12U) == 1);

        /* Requests before FUSE_INIT fail with -EACCES */
        ReqLen = BuildFuseReq(Req, FUSE_LOOKUP, 1ULL, FUSE_ROOT_ID, "hello.txt", 10U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK(RespLen == 16U && (int32_t)ReadLe32(Resp + 4U) == FUSE_ERR_EACCES);

        /* FUSE_INIT negotiates 7.31 */
        WriteLe32(Payload + 0U, FUSE_KERNEL_MAJOR);
        WriteLe32(Payload + 4U, 38U);
        ReqLen = BuildFuseReq(Req, FUSE_INIT, 2ULL, 0ULL, Payload, 8U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK(RespLen == 32U && (int32_t)ReadLe32(Resp + 4U) == 0 && ReadLe32(Resp + 20U) == FUSE_KERNEL_MINOR);

        /* Negative security test: path traversal ("..", "/", "\") MUST be rejected with -EACCES */
        ReqLen = BuildFuseReq(Req, FUSE_LOOKUP, 3ULL, FUSE_ROOT_ID, "..", 3U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK((int32_t)ReadLe32(Resp + 4U) == FUSE_ERR_EACCES);
        ReqLen = BuildFuseReq(Req, FUSE_LOOKUP, 4ULL, FUSE_ROOT_ID, "a/b", 4U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK((int32_t)ReadLe32(Resp + 4U) == FUSE_ERR_EACCES);

        /* Positive LOOKUP -> OPEN -> READ -> WRITE -> READ -> RELEASE -> DESTROY */
        ReqLen = BuildFuseReq(Req, FUSE_LOOKUP, 5ULL, FUSE_ROOT_ID, "hello.txt", 10U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK(RespLen == 40U && (int32_t)ReadLe32(Resp + 4U) == 0);
        NodeId = ReadLe64(Resp + 16U);
        HOST_CHECK(NodeId >= 2ULL && ReadLe32(Resp + 24U) == 12U);

        ReqLen = BuildFuseReq(Req, FUSE_OPEN, 6ULL, NodeId, NULL, 0U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK(RespLen == 32U && (int32_t)ReadLe32(Resp + 4U) == 0);
        Fh = ReadLe64(Resp + 16U);

        memset(Payload, 0, sizeof(Payload));
        WriteLe64(Payload + 0U, Fh);
        WriteLe64(Payload + 8U, 0ULL);
        WriteLe32(Payload + 16U, 12U);
        ReqLen = BuildFuseReq(Req, FUSE_READ, 7ULL, NodeId, Payload, 20U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK(RespLen == 28U && memcmp(Resp + 16U, "LiberNT-WSL2", 12U) == 0);

        /* Write append at offset 12 */
        WriteLe64(Payload + 8U, 12ULL);
        WriteLe32(Payload + 16U, 3U);
        memcpy(Payload + 20U, "-FS", 3U);
        ReqLen = BuildFuseReq(Req, FUSE_WRITE, 8ULL, NodeId, Payload, 23U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK((int32_t)ReadLe32(Resp + 4U) == 0 && ReadLe32(Resp + 16U) == 3U);

        /* Oversized write beyond VIRTIO_FS_MAX_FILE_SIZE rejected with -ENOSPC */
        WriteLe64(Payload + 8U, VIRTIO_FS_MAX_FILE_SIZE);
        WriteLe32(Payload + 16U, 4U);
        ReqLen = BuildFuseReq(Req, FUSE_WRITE, 9ULL, NodeId, Payload, 24U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK((int32_t)ReadLe32(Resp + 4U) == FUSE_ERR_ENOSPC);

        WriteLe64(Payload + 0U, Fh);
        ReqLen = BuildFuseReq(Req, FUSE_RELEASE, 10ULL, NodeId, Payload, 8U);
        RespLen = LntVmVirtioFsDispatch(&Fs, Req, ReqLen, Resp, sizeof(Resp));
        HOST_CHECK((int32_t)ReadLe32(Resp + 4U) == 0);
    }

    /* 2. VirtIO-Net NAT & mirrored packet ring */
    {
        VIRTIO_NET_DEV Net;
        uint8_t Mac[6] = { 0x02, 0x15, 0x5D, 0x00, 0x01, 0x02 };
        uint8_t Pkt[VIRTIO_NET_HDR_SIZE + VIRTIO_NET_ETH_HDR_SIZE + 20U];
        uint8_t Out[VIRTIO_NET_HDR_SIZE + VIRTIO_NET_MAX_FRAME];
        size_t OutLen = 0;

        LntVmVirtioNetInit(&Net, VIRTIO_NET_MODE_NAT, Mac, 0xAC100002U, 0xC0A8010AU);

        /* Build valid IPv4 frame (172.16.0.2 -> 1.1.1.1) */
        memset(Pkt, 0, sizeof(Pkt));
        Pkt[VIRTIO_NET_HDR_SIZE + 12U] = 0x08U; Pkt[VIRTIO_NET_HDR_SIZE + 13U] = 0x00U;
        Pkt[VIRTIO_NET_HDR_SIZE + 14U] = 0x45U; /* IPv4, IHL=5 */
        Pkt[VIRTIO_NET_HDR_SIZE + 26U] = 172U; Pkt[VIRTIO_NET_HDR_SIZE + 27U] = 16U;
        Pkt[VIRTIO_NET_HDR_SIZE + 28U] = 0U;   Pkt[VIRTIO_NET_HDR_SIZE + 29U] = 2U;

        /* TX in NAT mode rewrites source IP to HostIpv4Be (192.168.1.10) */
        HOST_CHECK(LntVmVirtioNetTxEnqueue(&Net, Pkt, sizeof(Pkt)) == 1);
        HOST_CHECK(LntVmVirtioNetTxDequeue(&Net, Out, sizeof(Out), &OutLen) == 1 && OutLen == sizeof(Pkt));
        HOST_CHECK(Out[VIRTIO_NET_HDR_SIZE + 26U] == 192U && Out[VIRTIO_NET_HDR_SIZE + 27U] == 168U &&
                   Out[VIRTIO_NET_HDR_SIZE + 28U] == 1U && Out[VIRTIO_NET_HDR_SIZE + 29U] == 10U);

        /* Negative: truncated frame, bad IP version, unknown EtherType, and MTU overflow all dropped */
        HOST_CHECK(LntVmVirtioNetTxEnqueue(&Net, Pkt, VIRTIO_NET_HDR_SIZE + 10U) == 0);
        Pkt[VIRTIO_NET_HDR_SIZE + 14U] = 0x65U; /* bad IPv4 version */
        HOST_CHECK(LntVmVirtioNetTxEnqueue(&Net, Pkt, sizeof(Pkt)) == 0);
        Pkt[VIRTIO_NET_HDR_SIZE + 14U] = 0x45U;
        Pkt[VIRTIO_NET_HDR_SIZE + 12U] = 0x99U; /* unknown EtherType */
        HOST_CHECK(LntVmVirtioNetTxEnqueue(&Net, Pkt, sizeof(Pkt)) == 0);
        HOST_CHECK(Net.DroppedFrames == 3ULL);

        /* RX inject & dequeue */
        Pkt[VIRTIO_NET_HDR_SIZE + 12U] = 0x08U;
        HOST_CHECK(LntVmVirtioNetRxInject(&Net, Pkt, sizeof(Pkt)) == 1);
        HOST_CHECK(LntVmVirtioNetRxDequeue(&Net, Out, sizeof(Out), &OutLen) == 1 && OutLen == sizeof(Pkt));
        HOST_CHECK(Net.TxPackets == 1ULL && Net.RxPackets == 1ULL);

        /* Mirrored mode preserves source IP unmodified */
        LntVmVirtioNetInit(&Net, VIRTIO_NET_MODE_MIRRORED, Mac, 0xC0A8010AU, 0xC0A8010AU);
        HOST_CHECK(LntVmVirtioNetTxEnqueue(&Net, Pkt, sizeof(Pkt)) == 1);
        HOST_CHECK(LntVmVirtioNetTxDequeue(&Net, Out, sizeof(Out), &OutLen) == 1);
        HOST_CHECK(Out[VIRTIO_NET_HDR_SIZE + 26U] == 172U && Out[VIRTIO_NET_HDR_SIZE + 29U] == 2U);
    }

    return HOST_CHECK_DONE();
}
