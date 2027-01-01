/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Linux x86-64 boot_params loader, virtio-mmio transport, 9P2000.L & virtio-vsock
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LNTVM_H_
#define _LNTVM_H_

#include <stdint.h>
#include <stddef.h>

#define LNTVM_LINUX_BOOT_MAGIC     0x53726448U /* "HdrS" */
#define LNTVM_VIRTIO_MMIO_MAGIC    0x74726976U /* "virt" */
#define LNTVM_VIRTIO_MMIO_VERSION  2U

#define LNTVM_VIRTIO_DEV_NET       1U
#define LNTVM_VIRTIO_DEV_BLK       2U
#define LNTVM_VIRTIO_DEV_CONSOLE   3U
#define LNTVM_VIRTIO_DEV_9P        9U
#define LNTVM_VIRTIO_DEV_VSOCK     19U

/* VirtIO MMIO register offsets (VirtIO 1.2 §4.2.2) */
#define VIRTIO_MMIO_MAGIC_VALUE    0x000U
#define VIRTIO_MMIO_VERSION        0x004U
#define VIRTIO_MMIO_DEVICE_ID      0x008U
#define VIRTIO_MMIO_VENDOR_ID      0x00CU
#define VIRTIO_MMIO_STATUS         0x070U

/* 9P2000.L message types for /mnt/c host filesystem sharing */
#define P9_TVERSION                100U
#define P9_RVERSION                101U
#define P9_TATTACH                 104U
#define P9_RATTACH                 105U

/* VirtIO VSOCK (hv_sock / AF_VSOCK) operations */
#define VIRTIO_VSOCK_OP_REQUEST    1U
#define VIRTIO_VSOCK_OP_RESPONSE   2U
#define VIRTIO_VSOCK_OP_RW         5U
#define VIRTIO_VSOCK_OP_CREDIT_UPDATE 6U

typedef struct _LNTVM_E820_ENTRY
{
    uint64_t Addr;
    uint64_t Size;
    uint32_t Type; /* 1=RAM, 2=Reserved */
} LNTVM_E820_ENTRY;

typedef struct _LNTVM_VIRTIO_MMIO_DEV
{
    uint32_t DeviceId;
    uint32_t VendorId;
    uint32_t Status;
    uint32_t QueueSel;
    uint32_t QueueNum;
    uint64_t QueueDesc;
} LNTVM_VIRTIO_MMIO_DEV;

typedef struct _LNTVM_VSOCK_HDR
{
    uint64_t SrcCid;
    uint64_t DstCid;
    uint32_t SrcPort;
    uint32_t DstPort;
    uint32_t Len;
    uint16_t Type;
    uint16_t Op;
    uint32_t Flags;
    uint32_t BufAlloc;
    uint32_t FwdCnt;
} LNTVM_VSOCK_HDR;

int LntVmValidateBzImage(const uint8_t *Image, size_t ImageSize, uint32_t *SetupBytesOut, uint16_t *BootProtoOut);
size_t LntVmBuildE820Map(uint64_t RamBytes, LNTVM_E820_ENTRY *Entries, size_t MaxEntries);

void LntVmVirtioInit(LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t DeviceId);
uint32_t LntVmVirtioMmioRead(const LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t Offset);
void LntVmVirtioMmioWrite(LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t Offset, uint32_t Value);

size_t LntVmHandleP9Version(const uint8_t *Req, size_t ReqSize, uint8_t *Resp, size_t RespCap);
int LntVmValidateVsockHeader(const LNTVM_VSOCK_HDR *Hdr, size_t PayloadBytes);

#endif /* _LNTVM_H_ */
