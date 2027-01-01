/*
 * PROJECT:     LiberNT Realtek PCIe 2.5GbE/GbE NDIS 6.20 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Hardware register programming, chip ID, multicast hash, and link decode
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "r8125.h"

static __inline UCHAR R8125Read8(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset)
{
    return READ_REGISTER_UCHAR(Adapter->MmioBase + Offset);
}

static __inline USHORT R8125Read16(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset)
{
    return READ_REGISTER_USHORT((PUSHORT)(Adapter->MmioBase + Offset));
}

static __inline ULONG R8125Read32(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset)
{
    return READ_REGISTER_ULONG((PULONG)(Adapter->MmioBase + Offset));
}

static __inline VOID R8125Write8(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset, _In_ UCHAR Value)
{
    WRITE_REGISTER_UCHAR(Adapter->MmioBase + Offset, Value);
}

static __inline VOID R8125Write16(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset, _In_ USHORT Value)
{
    WRITE_REGISTER_USHORT((PUSHORT)(Adapter->MmioBase + Offset), Value);
}

static __inline VOID R8125Write32(_In_ PR8125_ADAPTER Adapter, _In_ ULONG Offset, _In_ ULONG Value)
{
    WRITE_REGISTER_ULONG((PULONG)(Adapter->MmioBase + Offset), Value);
}

R8125_CHIP_FAMILY
R8125ClassifyChip(
    _In_ ULONG TcrValue)
{
    /* Realtek TxConfig (0x40) exposes hardware revision XID in bits [30:26] and [23:20]. */
    ULONG Xid = (TcrValue >> 20) & 0x7CF;

    switch (Xid)
    {
        case 0x609:
            return R8125Chip8125A;
        case 0x641:
        case 0x649:
            return R8125Chip8125B;
        case 0x64A:
            return R8125Chip8126A;
        case 0x240:
        case 0x340:
        case 0x408:
        case 0x409:
            return R8125Chip8136;
        default:
            if ((Xid & 0x600) == 0x600)
                return R8125Chip8125B;
            return R8125Chip8168;
    }
}

BOOLEAN
R8125Is8125Family(
    _In_ R8125_CHIP_FAMILY Family)
{
    return Family == R8125Chip8125A ||
           Family == R8125Chip8125B ||
           Family == R8125Chip8126A;
}

ULONG
R8125EthernetCrc32(
    _In_reads_bytes_(Length) const UCHAR *Data,
    _In_ ULONG Length)
{
    ULONG Crc = 0xFFFFFFFFUL;
    ULONG i, Bit;

    for (i = 0; i < Length; ++i)
    {
        UCHAR Byte = Data[i];
        for (Bit = 0; Bit < 8; ++Bit)
        {
            ULONG Mix = ((Crc >> 31) ^ (Byte & 1U)) & 1U;
            Crc <<= 1;
            if (Mix)
                Crc ^= 0x04C11DB7UL;
            Byte >>= 1;
        }
    }
    return Crc;
}

static ULONG
R8125ByteSwap32(
    _In_ ULONG Value)
{
    return ((Value & 0x000000FFUL) << 24) |
           ((Value & 0x0000FF00UL) << 8) |
           ((Value & 0x00FF0000UL) >> 8) |
           ((Value & 0xFF000000UL) >> 24);
}

VOID
R8125ComputeMulticastHash(
    _In_reads_(Count * R8125_ETH_ADDR_LEN) const UCHAR (*Addresses)[R8125_ETH_ADDR_LEN],
    _In_ ULONG Count,
    _Out_ PULONG Mar0,
    _Out_ PULONG Mar4)
{
    ULONG Filter[2] = { 0, 0 };
    ULONG i;

    for (i = 0; i < Count; ++i)
    {
        ULONG Bit = R8125EthernetCrc32(Addresses[i], R8125_ETH_ADDR_LEN) >> 26;
        Filter[Bit >> 5] |= 1UL << (Bit & 31);
    }

    /* Realtek PCIe NICs expect byte-swapped MAR0/MAR4 order. */
    *Mar0 = R8125ByteSwap32(Filter[1]);
    *Mar4 = R8125ByteSwap32(Filter[0]);
}

VOID
R8125DecodePhyStatus(
    _In_ USHORT PhyStatus,
    _In_ BOOLEAN Is8125Plus,
    _Out_ PBOOLEAN LinkUp,
    _Out_ PBOOLEAN FullDuplex,
    _Out_ PULONG64 SpeedBps)
{
    *LinkUp = (PhyStatus & R8125_PHY_LINK_UP) != 0;
    *FullDuplex = (PhyStatus & R8125_PHY_FULL_DUPLEX) != 0;

    if (!*LinkUp)
    {
        *SpeedBps = 0;
        return;
    }

    if (Is8125Plus && (PhyStatus & R8125_PHY_5000M))
        *SpeedBps = 5000000000ULL;
    else if (Is8125Plus && (PhyStatus & R8125_PHY_2500M))
        *SpeedBps = 2500000000ULL;
    else if (PhyStatus & R8125_PHY_1000M)
        *SpeedBps = 1000000000ULL;
    else if (PhyStatus & R8125_PHY_100M)
        *SpeedBps = 100000000ULL;
    else
        *SpeedBps = 10000000ULL;
}

ULONG
R8125BuildRcr(
    _In_ ULONG PacketFilter)
{
    ULONG Rcr = R8125_RCR_MXDMA_UNLIM | R8125_RCR_RXFTH_NONE;

    if (PacketFilter & NDIS_PACKET_TYPE_PROMISCUOUS)
        Rcr |= R8125_RCR_AAP | R8125_RCR_APM | R8125_RCR_AM | R8125_RCR_AB;
    if (PacketFilter & NDIS_PACKET_TYPE_DIRECTED)
        Rcr |= R8125_RCR_APM;
    if (PacketFilter & (NDIS_PACKET_TYPE_MULTICAST | NDIS_PACKET_TYPE_ALL_MULTICAST))
        Rcr |= R8125_RCR_AM;
    if (PacketFilter & NDIS_PACKET_TYPE_BROADCAST)
        Rcr |= R8125_RCR_AB;

    return Rcr;
}

NTSTATUS
R8125HwReset(
    _Inout_ PR8125_ADAPTER Adapter)
{
    ULONG Loops;

    R8125Write8(Adapter, R8125_REG_CR, R8125_CR_RESET);
    for (Loops = 0; Loops < 1000; ++Loops)
    {
        if ((R8125Read8(Adapter, R8125_REG_CR) & R8125_CR_RESET) == 0)
            return STATUS_SUCCESS;
        NdisStallExecution(10);
    }
    return STATUS_IO_TIMEOUT;
}

VOID
R8125HwReadMac(
    _Inout_ PR8125_ADAPTER Adapter)
{
    ULONG i;

    for (i = 0; i < R8125_ETH_ADDR_LEN; ++i)
    {
        Adapter->PermanentAddress[i] = R8125Read8(Adapter, R8125_REG_IDR0 + i);
        Adapter->CurrentAddress[i] = Adapter->PermanentAddress[i];
    }
}

VOID
R8125HwProgramRings(
    _Inout_ PR8125_ADAPTER Adapter)
{
    R8125Write8(Adapter, R8125_REG_CFG9346, R8125_CFG9346_UNLOCK);

    R8125Write32(Adapter, R8125_REG_TNPDS_LO, Adapter->TxRingPa.LowPart);
    R8125Write32(Adapter, R8125_REG_TNPDS_HI, (ULONG)Adapter->TxRingPa.HighPart);
    R8125Write32(Adapter, R8125_REG_RDSAR_LO, Adapter->RxRingPa.LowPart);
    R8125Write32(Adapter, R8125_REG_RDSAR_HI, (ULONG)Adapter->RxRingPa.HighPart);

    R8125Write16(Adapter, R8125_REG_RMS, (USHORT)(R8125_RX_BUFFER_SIZE - 1));
    R8125Write8(Adapter, R8125_REG_MTPS, 0x3F);
    R8125Write32(Adapter, R8125_REG_TCR, R8125_TCR_IFG_STD | R8125_TCR_MXDMA_UNLIM);

    R8125Write8(Adapter, R8125_REG_CFG9346, R8125_CFG9346_LOCK);
}

VOID
R8125HwApplyFilter(
    _Inout_ PR8125_ADAPTER Adapter)
{
    ULONG Mar0 = 0, Mar4 = 0;

    if (Adapter->PacketFilter & (NDIS_PACKET_TYPE_PROMISCUOUS | NDIS_PACKET_TYPE_ALL_MULTICAST))
    {
        Mar0 = 0xFFFFFFFFUL;
        Mar4 = 0xFFFFFFFFUL;
    }
    else if ((Adapter->PacketFilter & NDIS_PACKET_TYPE_MULTICAST) && Adapter->MulticastCount > 0)
    {
        R8125ComputeMulticastHash(Adapter->MulticastList, Adapter->MulticastCount, &Mar0, &Mar4);
    }

    R8125Write32(Adapter, R8125_REG_MAR0, Mar0);
    R8125Write32(Adapter, R8125_REG_MAR4, Mar4);
    R8125Write32(Adapter, R8125_REG_RCR, R8125BuildRcr(Adapter->PacketFilter));
}

VOID
R8125HwStart(
    _Inout_ PR8125_ADAPTER Adapter)
{
    R8125Write8(Adapter, R8125_REG_CR, R8125_CR_TX_ENABLE | R8125_CR_RX_ENABLE);
}

VOID
R8125HwStop(
    _Inout_ PR8125_ADAPTER Adapter)
{
    R8125Write8(Adapter, R8125_REG_CR, 0);
}

VOID
R8125HwEnableInterrupts(
    _Inout_ PR8125_ADAPTER Adapter)
{
    if (Adapter->Is8125Plus)
        R8125Write32(Adapter, R8125_REG_IMR0_8125, R8125_INT_MASK_DEFAULT);
    else
        R8125Write16(Adapter, R8125_REG_IMR_8168, (USHORT)R8125_INT_MASK_DEFAULT);
}

VOID
R8125HwDisableInterrupts(
    _Inout_ PR8125_ADAPTER Adapter)
{
    if (Adapter->Is8125Plus)
        R8125Write32(Adapter, R8125_REG_IMR0_8125, 0);
    else
        R8125Write16(Adapter, R8125_REG_IMR_8168, 0);
}

ULONG
R8125HwAckInterrupts(
    _Inout_ PR8125_ADAPTER Adapter)
{
    if (Adapter->Is8125Plus)
    {
        ULONG Isr = R8125Read32(Adapter, R8125_REG_ISR0_8125);
        if (Isr != 0 && Isr != 0xFFFFFFFFUL)
            R8125Write32(Adapter, R8125_REG_ISR0_8125, Isr);
        return Isr == 0xFFFFFFFFUL ? 0 : Isr;
    }
    else
    {
        USHORT Isr = R8125Read16(Adapter, R8125_REG_ISR_8168);
        if (Isr != 0 && Isr != 0xFFFFU)
            R8125Write16(Adapter, R8125_REG_ISR_8168, Isr);
        return Isr == 0xFFFFU ? 0 : (ULONG)Isr;
    }
}

VOID
R8125HwRingTxDoorbell(
    _Inout_ PR8125_ADAPTER Adapter)
{
    KeMemoryBarrier();
    if (Adapter->Is8125Plus)
        R8125Write16(Adapter, R8125_REG_TPPOLL_8125, R8125_TPPOLL_NPQ_8125);
    else
        R8125Write8(Adapter, R8125_REG_TPPOLL_8168, R8125_TPPOLL_NPQ);
}

VOID
R8125HwUpdateLink(
    _Inout_ PR8125_ADAPTER Adapter)
{
    USHORT PhyStatus = Adapter->Is8125Plus
        ? R8125Read16(Adapter, R8125_REG_PHYSTATUS)
        : (USHORT)R8125Read8(Adapter, R8125_REG_PHYSTATUS);

    R8125DecodePhyStatus(PhyStatus, Adapter->Is8125Plus,
                         &Adapter->LinkUp, &Adapter->FullDuplex, &Adapter->LinkSpeedBps);
}
