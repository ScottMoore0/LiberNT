/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify VirtIO 1.2 split-virtqueue DMA chains and 16550 COM1 UART emulation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "base/applications/lntvm/vq_uart.c"
#include <hostcheck.h>

int main(void)
{
    /* 1. Split-virtqueue chained descriptors (read header + write response) */
    {
        uint8_t Ram[16384];
        LNTVM_VIRTQUEUE Vq;
        VRING_DESC *Descs;
        VRING_AVAIL *Avail;
        VRING_USED *Used;
        VRING_DESC Chain[4];
        uint16_t Head = 0;
        size_t Len = 0;

        memset(Ram, 0, sizeof(Ram));
        memset(&Vq, 0, sizeof(Vq));
        Vq.Size = 8;
        Vq.DescGpa = 0x1000;
        Vq.AvailGpa = 0x2000;
        Vq.UsedGpa = 0x3000;

        Descs = (VRING_DESC *)(Ram + Vq.DescGpa);
        Descs[0].Addr = 0x0400; Descs[0].Len = 16; Descs[0].Flags = VRING_DESC_F_NEXT; Descs[0].Next = 1;
        Descs[1].Addr = 0x0800; Descs[1].Len = 512; Descs[1].Flags = VRING_DESC_F_WRITE; Descs[1].Next = 0;

        Avail = (VRING_AVAIL *)(Ram + Vq.AvailGpa);
        Avail->Ring[0] = 0;
        Avail->Idx = 1;

        HOST_CHECK(LntVmVqPopChain(&Vq, Ram, sizeof(Ram), &Head, Chain, 4, &Len) == 1);
        HOST_CHECK(Head == 0 && Len == 2 && Chain[0].Len == 16 && (Chain[1].Flags & VRING_DESC_F_WRITE));
        /* Empty after pop */
        HOST_CHECK(LntVmVqPopChain(&Vq, Ram, sizeof(Ram), &Head, Chain, 4, &Len) == 0);
        /* Push used */
        HOST_CHECK(LntVmVqPushUsed(&Vq, Ram, sizeof(Ram), Head, 512) == 1);
        Used = (VRING_USED *)(Ram + Vq.UsedGpa);
        HOST_CHECK(Used->Idx == 1 && Used->Ring[0].Id == 0 && Used->Ring[0].Len == 512);
    }

    /* 2. 16550 COM1 UART TX/RX + DLAB divisor latch */
    {
        LNTVM_UART16550 U;
        LntVmUartInit(&U);
        LntVmUartWrite(&U, 3, 0x83); /* DLAB=1 */
        LntVmUartWrite(&U, 0, 0x01); /* 115200 baud DLL=1 */
        LntVmUartWrite(&U, 1, 0x00);
        HOST_CHECK(LntVmUartRead(&U, 0) == 0x01 && LntVmUartRead(&U, 1) == 0x00);
        LntVmUartWrite(&U, 3, 0x03); /* DLAB=0 */
        LntVmUartWrite(&U, 0, 'O');
        LntVmUartWrite(&U, 0, 'K');
        HOST_CHECK(U.TxLen == 2 && U.TxBuf[0] == 'O' && U.TxBuf[1] == 'K');
        LntVmUartPushRx(&U, 'A');
        HOST_CHECK((LntVmUartRead(&U, 5) & 0x01) == 0x01);
        HOST_CHECK(LntVmUartRead(&U, 0) == 'A');
        HOST_CHECK((LntVmUartRead(&U, 5) & 0x01) == 0x00);
    }

    return HOST_CHECK_DONE();
}
