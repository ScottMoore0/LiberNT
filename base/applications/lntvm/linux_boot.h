/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Linux x86-64 bzImage loader, E820/long-mode page tables, VirtIO-BLK & VSOCK
 */

#ifndef _LNTVM_LINUX_BOOT_H_
#define _LNTVM_LINUX_BOOT_H_

#include <stdint.h>
#include <stddef.h>

#define LNTVM_BOOT_PARAMS_GPA   0x00007000ULL
#define LNTVM_CMDLINE_GPA       0x00020000ULL
#define LNTVM_PML4_GPA          0x00009000ULL
#define LNTVM_PDPT_GPA          0x0000A000ULL
#define LNTVM_PD_GPA            0x0000B000ULL
#define LNTVM_KERNEL_LOAD_GPA   0x00100000ULL

#define LNTVM_E820_RAM          1U
#define LNTVM_E820_RESERVED     2U

/* VirtIO-BLK request types (OASIS VirtIO 1.2 §5.2.6) */
#define VIRTIO_BLK_T_IN         0U
#define VIRTIO_BLK_T_OUT        1U
#define VIRTIO_BLK_T_FLUSH      4U
#define VIRTIO_BLK_S_OK         0U
#define VIRTIO_BLK_S_IOERR      1U
#define VIRTIO_BLK_S_UNSUPP     2U

/* VirtIO-VSOCK operations (OASIS VirtIO 1.2 §5.10.6) */
#define VIRTIO_VSOCK_TYPE_STREAM    1U
#define VIRTIO_VSOCK_OP_REQUEST     1U
#define VIRTIO_VSOCK_OP_RESPONSE    2U
#define VIRTIO_VSOCK_OP_RST         3U
#define VIRTIO_VSOCK_OP_SHUTDOWN    4U
#define VIRTIO_VSOCK_OP_RW          5U
#define VIRTIO_VSOCK_OP_CREDIT_UPD  6U

#pragma pack(push, 1)
typedef struct _LNTVM_E820_ENTRY
{
    uint64_t Addr;
    uint64_t Size;
    uint32_t Type;
} LNTVM_E820_ENTRY;

typedef struct _VIRTIO_BLK_REQ_HDR
{
    uint32_t Type;
    uint32_t Reserved;
    uint64_t Sector;
} VIRTIO_BLK_REQ_HDR;

typedef struct _VIRTIO_VSOCK_HDR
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
} VIRTIO_VSOCK_HDR;
#pragma pack(pop)

typedef struct _LNTVM_BOOT_STATE
{
    uint64_t EntryRip;
    uint64_t BootParamsGpa;
    uint64_t Cr3;
    uint64_t InitrdGpa;
    uint32_t InitrdSize;
    uint16_t ProtocolVersion;
} LNTVM_BOOT_STATE;

int LntVmLoadBzImage(uint8_t *GuestRam, size_t RamSize,
                     const uint8_t *BzImage, size_t BzSize,
                     const uint8_t *Initrd, size_t InitrdSize,
                     const char *Cmdline, LNTVM_BOOT_STATE *OutState);

uint8_t LntVmVirtioBlkExecute(uint8_t *DiskImage, size_t DiskBytes,
                              const VIRTIO_BLK_REQ_HDR *Req,
                              uint8_t *DataBuf, size_t DataLen);

int LntVmVirtioVsockHandle(const VIRTIO_VSOCK_HDR *RxHdr, VIRTIO_VSOCK_HDR *TxHdr);

#endif /* _LNTVM_LINUX_BOOT_H_ */
