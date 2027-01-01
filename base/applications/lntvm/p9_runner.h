/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     9P2000.L /mnt/c filesystem protocol handler & full VM event loop dispatcher
 */

#ifndef _LNTVM_P9_RUNNER_H_
#define _LNTVM_P9_RUNNER_H_

#include <stdint.h>
#include <stddef.h>
#include "vq_uart.h"
#include "linux_boot.h"

/* 9P2000.L message types */
#define P9L_RLERROR         7U
#define P9L_TLOPEN          12U
#define P9L_RLOPEN          13U
#define P9L_TVERSION        100U
#define P9L_RVERSION        101U
#define P9L_TATTACH         104U
#define P9L_RATTACH         105U
#define P9L_TWALK           110U
#define P9L_RWALK           111U
#define P9L_TOPEN           112U
#define P9L_ROPEN           113U
#define P9L_TREAD           116U
#define P9L_RREAD           117U
#define P9L_TWRITE          118U
#define P9L_RWRITE          119U
#define P9L_TCLUNK          120U
#define P9L_RCLUNK          121U

#define P9L_QTDIR           0x80U
#define P9L_QTFILE          0x00U

#define P9L_MAX_FIDS        32U
#define P9L_MAX_FILES       16U
#define P9L_MAX_FILE_BYTES  1024U
#define P9L_MAX_PATH        128U

typedef struct _P9L_FILE
{
    uint32_t InUse;
    uint32_t IsDir;
    uint64_t QidPath;
    char Name[P9L_MAX_PATH];
    uint8_t Data[P9L_MAX_FILE_BYTES];
    uint32_t Size;
} P9L_FILE;

typedef struct _P9L_FID
{
    uint32_t InUse;
    uint32_t Fid;
    uint32_t FileIndex;
    uint32_t Opened;
} P9L_FID;

typedef struct _P9L_SERVER
{
    uint32_t Msize;
    char MountTag[32];
    P9L_FILE Files[P9L_MAX_FILES];
    P9L_FID Fids[P9L_MAX_FIDS];
} P9L_SERVER;

/* VM event loop MMIO base slots */
#define LNTVM_MMIO_BLK_BASE     0xD0000000ULL
#define LNTVM_MMIO_VSOCK_BASE   0xD0001000ULL
#define LNTVM_MMIO_9P_BASE      0xD0002000ULL
#define LNTVM_MMIO_SLOT_SIZE    0x1000ULL

#define LNTVM_EXIT_KIND_PIO     1U
#define LNTVM_EXIT_KIND_BLK     2U
#define LNTVM_EXIT_KIND_VSOCK   3U
#define LNTVM_EXIT_KIND_9P      4U
#define LNTVM_EXIT_KIND_HALT    5U

typedef struct _LNTVM_VM_LOOP
{
    LNTVM_UART16550 Uart;
    P9L_SERVER P9;
    uint8_t *DiskImage;
    size_t DiskBytes;
    uint32_t BlkOps;
    uint32_t VsockOps;
    uint32_t P9Ops;
    uint32_t UartOps;
} LNTVM_VM_LOOP;

void LntVmP9Init(P9L_SERVER *Srv, const char *MountTag);
int LntVmP9AddFile(P9L_SERVER *Srv, const char *RelPath, const uint8_t *Data, uint32_t Size);
size_t LntVmP9Dispatch(P9L_SERVER *Srv, const uint8_t *Req, size_t ReqLen,
                       uint8_t *Resp, size_t RespCap);

void LntVmLoopInit(LNTVM_VM_LOOP *Loop, const char *MountTag, uint8_t *DiskImage, size_t DiskBytes);
int LntVmLoopHandlePio(LNTVM_VM_LOOP *Loop, uint16_t Port, uint8_t IsWrite, uint8_t *Value);
int LntVmLoopHandleBlk(LNTVM_VM_LOOP *Loop, const VIRTIO_BLK_REQ_HDR *Req,
                       uint8_t *DataBuf, size_t DataLen, uint8_t *StatusOut);
int LntVmLoopHandleVsock(LNTVM_VM_LOOP *Loop, const VIRTIO_VSOCK_HDR *Rx, VIRTIO_VSOCK_HDR *Tx);
size_t LntVmLoopHandle9p(LNTVM_VM_LOOP *Loop, const uint8_t *Req, size_t ReqLen,
                         uint8_t *Resp, size_t RespCap);

#endif /* _LNTVM_P9_RUNNER_H_ */
