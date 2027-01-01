/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify Linux bzImage boot protocol, E820 map, virtio-mmio, 9P2000.L & vsock
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "base/applications/lntvm/virtio_dev.c"
#include <hostcheck.h>

int main(void)
{
    /* 1. bzImage validation */
    {
        uint8_t Img[4096];
        uint32_t SetupBytes = 0;
        uint16_t Proto = 0;
        memset(Img, 0, sizeof(Img));
        Img[0x1F1] = 2; /* 2 setup sectors -> (2+1)*512 = 1536 bytes */
        Img[0x1FE] = 0x55; Img[0x1FF] = 0xAA;
        WrLe32(Img + 0x202, LNTVM_LINUX_BOOT_MAGIC);
        WrLe16(Img + 0x206, 0x020F);
        HOST_CHECK(LntVmValidateBzImage(Img, sizeof(Img), &SetupBytes, &Proto) == 1);
        HOST_CHECK(SetupBytes == 1536 && Proto == 0x020F);
        Img[0x202] = 0;
        HOST_CHECK(LntVmValidateBzImage(Img, sizeof(Img), &SetupBytes, &Proto) == 0);
    }

    /* 2. E820 memory map splitting around 3 GiB MMIO hole */
    {
        LNTVM_E820_ENTRY Map[4];
        size_t n = LntVmBuildE820Map(5ULL * 1024 * 1024 * 1024, Map, 4);
        HOST_CHECK(n == 3);
        HOST_CHECK(Map[0].Addr == 0 && Map[1].Addr == 0x100000ULL && Map[2].Addr == 0x100000000ULL);
        HOST_CHECK(Map[2].Size == 2ULL * 1024 * 1024 * 1024);
    }

    /* 3. VirtIO MMIO register protocol */
    {
        LNTVM_VIRTIO_MMIO_DEV Dev;
        LntVmVirtioInit(&Dev, LNTVM_VIRTIO_DEV_BLK);
        HOST_CHECK(LntVmVirtioMmioRead(&Dev, VIRTIO_MMIO_MAGIC_VALUE) == LNTVM_VIRTIO_MMIO_MAGIC);
        HOST_CHECK(LntVmVirtioMmioRead(&Dev, VIRTIO_MMIO_VERSION) == 2);
        HOST_CHECK(LntVmVirtioMmioRead(&Dev, VIRTIO_MMIO_DEVICE_ID) == LNTVM_VIRTIO_DEV_BLK);
        LntVmVirtioMmioWrite(&Dev, VIRTIO_MMIO_STATUS, 0x07);
        HOST_CHECK(LntVmVirtioMmioRead(&Dev, VIRTIO_MMIO_STATUS) == 0x07);
        LntVmVirtioMmioWrite(&Dev, VIRTIO_MMIO_STATUS, 0x00);
        HOST_CHECK(LntVmVirtioMmioRead(&Dev, VIRTIO_MMIO_STATUS) == 0x00);
    }

    /* 4. 9P2000.L Tversion -> Rversion negotiation */
    {
        uint8_t Req[32], Resp[32];
        size_t Rlen;
        memset(Req, 0, sizeof(Req));
        WrLe32(Req + 0, 21);
        Req[4] = P9_TVERSION;
        WrLe16(Req + 5, 0xFFFF);
        WrLe32(Req + 7, 131072);
        WrLe16(Req + 11, 8);
        memcpy(Req + 13, "9P2000.L", 8);
        Rlen = LntVmHandleP9Version(Req, 21, Resp, sizeof(Resp));
        HOST_CHECK(Rlen == 21 && Resp[4] == P9_RVERSION && RdLe32(Resp + 7) == 65536);
        HOST_CHECK(memcmp(Resp + 13, "9P2000.L", 8) == 0);
    }

    /* 5. VirtIO VSOCK header validation */
    {
        LNTVM_VSOCK_HDR Hdr;
        memset(&Hdr, 0, sizeof(Hdr));
        Hdr.SrcCid = 2; Hdr.DstCid = 3; Hdr.Op = VIRTIO_VSOCK_OP_RW; Hdr.Len = 64;
        HOST_CHECK(LntVmValidateVsockHeader(&Hdr, 64) == 1);
        HOST_CHECK(LntVmValidateVsockHeader(&Hdr, 32) == 0);
    }

    return HOST_CHECK_DONE();
}
