/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Linux bzImage boot loader, VirtIO-BLK, and VirtIO-VSOCK unit tests
 */

#include <hostcheck.h>
#include <stdlib.h>
#include <string.h>
#include "linux_boot.c"

int main(void)
{
    uint8_t *Ram = (uint8_t *)calloc(1, 8U * 1024U * 1024U);
    uint8_t Bz[4096];
    const uint8_t Initrd[128] = { 0x30, 0x37, 0x30, 0x37, 0x30, 0x31 }; /* cpio newc magic */
    LNTVM_BOOT_STATE Boot;
    uint8_t Disk[4096];
    uint8_t Sec[512];
    VIRTIO_BLK_REQ_HDR BlkReq;
    VIRTIO_VSOCK_HDR Rx, Tx;

    HOST_CHECK(Ram != NULL);
    memset(Bz, 0, sizeof(Bz));
    Bz[0x1F1U] = 4; /* 4 setup sectors => payload starts at 5*512 = 2560 */
    Bz[0x202U] = 'H'; Bz[0x203U] = 'd'; Bz[0x204U] = 'r'; Bz[0x205U] = 'S';
    Bz[0x206U] = 0x0FU; Bz[0x207U] = 0x02U; /* protocol 2.15 */
    Bz[2560] = 0x90U; Bz[2560 + 0x200] = 0xC3U;

    HOST_CHECK(LntVmLoadBzImage(Ram, 8U * 1024U * 1024U, Bz, sizeof(Bz),
                                Initrd, sizeof(Initrd), "console=ttyS0 root=/dev/vda", &Boot) == 1);
    HOST_CHECK(Boot.EntryRip == 0x100200ULL);
    HOST_CHECK(Boot.Cr3 == LNTVM_PML4_GPA);
    HOST_CHECK(Boot.ProtocolVersion == 0x020FU);
    HOST_CHECK(Ram[LNTVM_KERNEL_LOAD_GPA + 0x200U] == 0xC3U);
    HOST_CHECK(strcmp((const char *)(Ram + LNTVM_CMDLINE_GPA), "console=ttyS0 root=/dev/vda") == 0);
    HOST_CHECK(memcmp(Ram + Boot.InitrdGpa, Initrd, 6) == 0);

    /* VirtIO-BLK write + read + out-of-range reject */
    memset(Disk, 0, sizeof(Disk));
    memset(Sec, 0x5A, sizeof(Sec));
    memset(&BlkReq, 0, sizeof(BlkReq));
    BlkReq.Type = VIRTIO_BLK_T_OUT;
    BlkReq.Sector = 3;
    HOST_CHECK(LntVmVirtioBlkExecute(Disk, sizeof(Disk), &BlkReq, Sec, sizeof(Sec)) == VIRTIO_BLK_S_OK);
    memset(Sec, 0, sizeof(Sec));
    BlkReq.Type = VIRTIO_BLK_T_IN;
    HOST_CHECK(LntVmVirtioBlkExecute(Disk, sizeof(Disk), &BlkReq, Sec, sizeof(Sec)) == VIRTIO_BLK_S_OK);
    HOST_CHECK(Sec[0] == 0x5AU && Sec[511] == 0x5AU);
    BlkReq.Sector = 99;
    HOST_CHECK(LntVmVirtioBlkExecute(Disk, sizeof(Disk), &BlkReq, Sec, sizeof(Sec)) == VIRTIO_BLK_S_IOERR);

    /* VirtIO-VSOCK connect handshake + credit update */
    memset(&Rx, 0, sizeof(Rx));
    Rx.SrcCid = 3; Rx.DstCid = 2; Rx.SrcPort = 50000; Rx.DstPort = 2222;
    Rx.Type = VIRTIO_VSOCK_TYPE_STREAM; Rx.Op = VIRTIO_VSOCK_OP_REQUEST;
    HOST_CHECK(LntVmVirtioVsockHandle(&Rx, &Tx) == 1);
    HOST_CHECK(Tx.Op == VIRTIO_VSOCK_OP_RESPONSE && Tx.SrcCid == 2 && Tx.DstCid == 3);
    Rx.Op = VIRTIO_VSOCK_OP_RW; Rx.Len = 256; Rx.FwdCnt = 100;
    HOST_CHECK(LntVmVirtioVsockHandle(&Rx, &Tx) == 1);
    HOST_CHECK(Tx.Op == VIRTIO_VSOCK_OP_CREDIT_UPD && Tx.FwdCnt == 356U);

    free(Ram);
    HOST_CHECK_DONE();
}
