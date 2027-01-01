/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     9P2000.L /mnt/c filesystem protocol & full lntvm event-loop dispatcher tests
 */

#include <hostcheck.h>
#include <string.h>
#include "vq_uart.c"
#include "linux_boot.c"
#include "p9_runner.c"

static size_t BuildP9Header(uint8_t *Buf, uint8_t Type, uint16_t Tag, uint32_t TotalLen)
{
    P9Wr32(Buf, TotalLen);
    Buf[4] = Type;
    P9Wr16(Buf + 5, Tag);
    return 7U;
}

int main(void)
{
    LNTVM_VM_LOOP Loop;
    uint8_t Disk[2048];
    uint8_t Req[256], Resp[256];
    uint8_t Sector[512];
    uint8_t BlkStatus = 0xFFU;
    uint8_t Ch;
    VIRTIO_BLK_REQ_HDR BlkReq;
    VIRTIO_VSOCK_HDR VsRx, VsTx;
    size_t N;
    const uint8_t Hello[] = "Hello from /mnt/c";

    memset(Disk, 0, sizeof(Disk));
    LntVmLoopInit(&Loop, "mnt_c", Disk, sizeof(Disk));
    HOST_CHECK(LntVmP9AddFile(&Loop.P9, "hello.txt", Hello, (uint32_t)sizeof(Hello) - 1U) == 1);

    /* 1. COM1 UART PIO dispatch */
    Ch = 'A';
    HOST_CHECK(LntVmLoopHandlePio(&Loop, 0x3F8U, 1U, &Ch) == 1);
    HOST_CHECK(Loop.Uart.TxLen == 1U && Loop.Uart.TxBuf[0] == 'A');

    /* 2. VirtIO-BLK write + read round-trip */
    memset(Sector, 0x5A, sizeof(Sector));
    BlkReq.Type = VIRTIO_BLK_T_OUT; BlkReq.Reserved = 0U; BlkReq.Sector = 1ULL;
    HOST_CHECK(LntVmLoopHandleBlk(&Loop, &BlkReq, Sector, sizeof(Sector), &BlkStatus) == 1);
    memset(Sector, 0, sizeof(Sector));
    BlkReq.Type = VIRTIO_BLK_T_IN;
    HOST_CHECK(LntVmLoopHandleBlk(&Loop, &BlkReq, Sector, sizeof(Sector), &BlkStatus) == 1);
    HOST_CHECK(Sector[0] == 0x5AU && Sector[511] == 0x5AU);

    /* 3. VirtIO-VSOCK connect handshake */
    memset(&VsRx, 0, sizeof(VsRx));
    VsRx.SrcCid = 3ULL; VsRx.DstCid = 2ULL; VsRx.SrcPort = 5000U; VsRx.DstPort = 2222U;
    VsRx.Type = VIRTIO_VSOCK_TYPE_STREAM; VsRx.Op = VIRTIO_VSOCK_OP_REQUEST;
    HOST_CHECK(LntVmLoopHandleVsock(&Loop, &VsRx, &VsTx) == 1);
    HOST_CHECK(VsTx.Op == VIRTIO_VSOCK_OP_RESPONSE);

    /* 4. 9P2000.L: Tversion -> Tattach -> Twalk -> Topen -> Tread -> Twrite -> Tclunk */
    BuildP9Header(Req, P9L_TVERSION, 0xFFFFU, 7U + 4U + 2U + 8U);
    P9Wr32(Req + 7, 4096U); P9Wr16(Req + 11, 8U); memcpy(Req + 13, "9P2000.L", 8U);
    N = LntVmLoopHandle9p(&Loop, Req, 21U, Resp, sizeof(Resp));
    HOST_CHECK(N == 21U && Resp[4] == P9L_RVERSION && P9Rd32(Resp + 7) == 4096U);

    BuildP9Header(Req, P9L_TATTACH, 1U, 15U);
    P9Wr32(Req + 7, 10U); P9Wr32(Req + 11, 0xFFFFFFFFU);
    N = LntVmLoopHandle9p(&Loop, Req, 15U, Resp, sizeof(Resp));
    HOST_CHECK(N == 20U && Resp[4] == P9L_RATTACH);

    /* Reject path traversal ".." */
    BuildP9Header(Req, P9L_TWALK, 2U, 17U + 2U + 2U);
    P9Wr32(Req + 7, 10U); P9Wr32(Req + 11, 11U); P9Wr16(Req + 15, 1U); P9Wr16(Req + 17, 2U);
    Req[19] = '.'; Req[20] = '.';
    N = LntVmLoopHandle9p(&Loop, Req, 21U, Resp, sizeof(Resp));
    HOST_CHECK(N == 11U && Resp[4] == P9L_RLERROR && P9Rd32(Resp + 7) == 13U);

    /* Valid Twalk to hello.txt */
    BuildP9Header(Req, P9L_TWALK, 3U, 17U + 2U + 9U);
    P9Wr32(Req + 7, 10U); P9Wr32(Req + 11, 12U); P9Wr16(Req + 15, 1U); P9Wr16(Req + 17, 9U);
    memcpy(Req + 19, "hello.txt", 9U);
    N = LntVmLoopHandle9p(&Loop, Req, 28U, Resp, sizeof(Resp));
    HOST_CHECK(N == 22U && Resp[4] == P9L_RWALK);

    /* Topen fid 12 */
    BuildP9Header(Req, P9L_TOPEN, 4U, 12U);
    P9Wr32(Req + 7, 12U); Req[11] = 2U;
    N = LntVmLoopHandle9p(&Loop, Req, 12U, Resp, sizeof(Resp));
    HOST_CHECK(N == 24U && Resp[4] == P9L_ROPEN);

    /* Tread fid 12 */
    BuildP9Header(Req, P9L_TREAD, 5U, 23U);
    P9Wr32(Req + 7, 12U); P9Wr64(Req + 11, 0ULL); P9Wr32(Req + 19, 64U);
    N = LntVmLoopHandle9p(&Loop, Req, 23U, Resp, sizeof(Resp));
    HOST_CHECK(Resp[4] == P9L_RREAD && P9Rd32(Resp + 7) == 17U);
    HOST_CHECK(memcmp(Resp + 11, "Hello from /mnt/c", 17U) == 0);

    /* Twrite append "!" at offset 17 */
    BuildP9Header(Req, P9L_TWRITE, 6U, 24U);
    P9Wr32(Req + 7, 12U); P9Wr64(Req + 11, 17ULL); P9Wr32(Req + 19, 1U); Req[23] = '!';
    N = LntVmLoopHandle9p(&Loop, Req, 24U, Resp, sizeof(Resp));
    HOST_CHECK(N == 11U && Resp[4] == P9L_RWRITE && P9Rd32(Resp + 7) == 1U);

    /* Tclunk fid 12 */
    BuildP9Header(Req, P9L_TCLUNK, 7U, 11U);
    P9Wr32(Req + 7, 12U);
    N = LntVmLoopHandle9p(&Loop, Req, 11U, Resp, sizeof(Resp));
    HOST_CHECK(N == 7U && Resp[4] == P9L_RCLUNK);

    HOST_CHECK(Loop.UartOps == 1U && Loop.BlkOps == 2U && Loop.VsockOps == 1U && Loop.P9Ops == 7U);
    HOST_CHECK_DONE();
}
