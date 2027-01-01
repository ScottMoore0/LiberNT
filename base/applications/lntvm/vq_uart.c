/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO 1.2 Split-Virtqueue DMA engine & 16550 UART COM1 emulation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "vq_uart.h"

int LntVmVqPopChain(LNTVM_VIRTQUEUE *Vq, uint8_t *GuestRam, size_t RamSize,
                    uint16_t *HeadIdxOut, VRING_DESC *ChainOut, size_t MaxChain, size_t *ChainLenOut)
{
    const VRING_AVAIL *Avail;
    const VRING_DESC *Descs;
    uint16_t AvailIdx, Head, Cur;
    size_t Count = 0;

    if (!Vq || !GuestRam || !HeadIdxOut || !ChainOut || !ChainLenOut || Vq->Size == 0 || (Vq->Size & (Vq->Size - 1)) != 0)
        return 0;
    if (Vq->DescGpa + (size_t)Vq->Size * sizeof(VRING_DESC) > RamSize)
        return 0;
    if (Vq->AvailGpa + sizeof(uint16_t) * (2U + Vq->Size) > RamSize)
        return 0;

    Descs = (const VRING_DESC *)(GuestRam + Vq->DescGpa);
    Avail = (const VRING_AVAIL *)(GuestRam + Vq->AvailGpa);
    AvailIdx = Avail->Idx;
    if (Vq->LastAvailIdx == AvailIdx)
        return 0; /* Queue empty */

    Head = Avail->Ring[Vq->LastAvailIdx & (Vq->Size - 1)];
    if (Head >= Vq->Size)
        return 0;

    Cur = Head;
    for (;;)
    {
        VRING_DESC D;
        if (Count >= MaxChain || Count >= Vq->Size || Cur >= Vq->Size)
            return 0;
        D = Descs[Cur];
        if (D.Addr > RamSize || D.Len > RamSize - D.Addr)
            return 0;
        ChainOut[Count++] = D;
        if (!(D.Flags & VRING_DESC_F_NEXT))
            break;
        Cur = D.Next;
    }

    Vq->LastAvailIdx++;
    *HeadIdxOut = Head;
    *ChainLenOut = Count;
    return 1;
}

int LntVmVqPushUsed(LNTVM_VIRTQUEUE *Vq, uint8_t *GuestRam, size_t RamSize, uint16_t HeadIdx, uint32_t BytesWritten)
{
    VRING_USED *Used;
    uint16_t Slot;

    if (!Vq || !GuestRam || Vq->Size == 0 || (Vq->Size & (Vq->Size - 1)) != 0)
        return 0;
    if (Vq->UsedGpa + sizeof(uint16_t) * 2U + (size_t)Vq->Size * sizeof(VRING_USED_ELEM) > RamSize)
        return 0;

    Used = (VRING_USED *)(GuestRam + Vq->UsedGpa);
    Slot = Used->Idx & (Vq->Size - 1);
    Used->Ring[Slot].Id = HeadIdx;
    Used->Ring[Slot].Len = BytesWritten;
    Used->Idx++;
    return 1;
}

void LntVmUartInit(LNTVM_UART16550 *Uart)
{
    memset(Uart, 0, sizeof(*Uart));
    Uart->Lcr = 0x03; /* 8N1 */
}

void LntVmUartPushRx(LNTVM_UART16550 *Uart, uint8_t Byte)
{
    size_t Next = (Uart->RxTail + 1) % sizeof(Uart->RxBuf);
    if (Next != Uart->RxHead)
    {
        Uart->RxBuf[Uart->RxTail] = Byte;
        Uart->RxTail = Next;
    }
}

uint8_t LntVmUartRead(LNTVM_UART16550 *Uart, uint16_t RegOffset)
{
    switch (RegOffset & 7U)
    {
        case 0:
            if (Uart->Lcr & 0x80) return Uart->Dll;
            if (Uart->RxHead != Uart->RxTail)
            {
                uint8_t b = Uart->RxBuf[Uart->RxHead];
                Uart->RxHead = (Uart->RxHead + 1) % sizeof(Uart->RxBuf);
                return b;
            }
            return 0;
        case 1: return (Uart->Lcr & 0x80) ? Uart->Dlm : Uart->Ier;
        case 2: return (Uart->RxHead != Uart->RxTail) ? 0x04 : 0x01; /* IIR: RX data avail or none */
        case 3: return Uart->Lcr;
        case 4: return Uart->Mcr;
        case 5: return (uint8_t)(0x60 | ((Uart->RxHead != Uart->RxTail) ? 0x01 : 0x00)); /* LSR: THRE|TEMT|DR */
        case 6: return 0xB0; /* MSR: DCD|DSR|CTS */
        case 7: return Uart->Scr;
        default: return 0;
    }
}

void LntVmUartWrite(LNTVM_UART16550 *Uart, uint16_t RegOffset, uint8_t Value)
{
    switch (RegOffset & 7U)
    {
        case 0:
            if (Uart->Lcr & 0x80)
                Uart->Dll = Value;
            else if (Uart->TxLen < sizeof(Uart->TxBuf))
                Uart->TxBuf[Uart->TxLen++] = Value;
            break;
        case 1:
            if (Uart->Lcr & 0x80) Uart->Dlm = Value;
            else Uart->Ier = Value;
            break;
        case 3: Uart->Lcr = Value; break;
        case 4: Uart->Mcr = Value; break;
        case 7: Uart->Scr = Value; break;
        default: break;
    }
}
