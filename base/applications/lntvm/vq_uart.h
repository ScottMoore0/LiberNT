/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO 1.2 Split-Virtqueue DMA engine & 16550 UART COM1 emulation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LNTVM_VQ_UART_H_
#define _LNTVM_VQ_UART_H_

#include <stdint.h>
#include <stddef.h>

#define VRING_DESC_F_NEXT  1U
#define VRING_DESC_F_WRITE 2U

typedef struct _VRING_DESC
{
    uint64_t Addr;
    uint32_t Len;
    uint16_t Flags;
    uint16_t Next;
} VRING_DESC;

typedef struct _VRING_AVAIL
{
    uint16_t Flags;
    uint16_t Idx;
    uint16_t Ring[1];
} VRING_AVAIL;

typedef struct _VRING_USED_ELEM
{
    uint32_t Id;
    uint32_t Len;
} VRING_USED_ELEM;

typedef struct _VRING_USED
{
    uint16_t Flags;
    uint16_t Idx;
    VRING_USED_ELEM Ring[1];
} VRING_USED;

typedef struct _LNTVM_VIRTQUEUE
{
    uint16_t Size;
    uint16_t LastAvailIdx;
    uint64_t DescGpa;
    uint64_t AvailGpa;
    uint64_t UsedGpa;
} LNTVM_VIRTQUEUE;

typedef struct _LNTVM_UART16550
{
    uint8_t Ier;
    uint8_t Lcr;
    uint8_t Mcr;
    uint8_t Scr;
    uint8_t Dll;
    uint8_t Dlm;
    uint8_t TxBuf[256];
    size_t  TxLen;
    uint8_t RxBuf[64];
    size_t  RxHead;
    size_t  RxTail;
} LNTVM_UART16550;

/* Split-virtqueue DMA over flat guest RAM */
int LntVmVqPopChain(LNTVM_VIRTQUEUE *Vq, uint8_t *GuestRam, size_t RamSize,
                    uint16_t *HeadIdxOut, VRING_DESC *ChainOut, size_t MaxChain, size_t *ChainLenOut);
int LntVmVqPushUsed(LNTVM_VIRTQUEUE *Vq, uint8_t *GuestRam, size_t RamSize, uint16_t HeadIdx, uint32_t BytesWritten);

/* 16550 UART (0x3F8..0x3FF) */
void LntVmUartInit(LNTVM_UART16550 *Uart);
void LntVmUartPushRx(LNTVM_UART16550 *Uart, uint8_t Byte);
uint8_t LntVmUartRead(LNTVM_UART16550 *Uart, uint16_t RegOffset);
void LntVmUartWrite(LNTVM_UART16550 *Uart, uint16_t RegOffset, uint8_t Value);

#endif /* _LNTVM_VQ_UART_H_ */
