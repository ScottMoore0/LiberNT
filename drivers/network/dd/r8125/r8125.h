/*
 * PROJECT:     LiberNT Realtek PCIe 2.5GbE/GbE NDIS 6.20 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     RTL8125/RTL8126/RTL8168 register definitions and adapter state
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

#include <ndis.h>

#define R8125_TAG               '521R'
#define R8125_ETH_ADDR_LEN      6
#define R8125_ETH_HEADER_LEN    14
#define R8125_MAX_MTU           1500
#define R8125_MAX_FRAME_SIZE    (R8125_MAX_MTU + R8125_ETH_HEADER_LEN)
#define R8125_RX_BUFFER_SIZE    2048
#define R8125_TX_RING_SIZE      128
#define R8125_RX_RING_SIZE      128
#define R8125_MAX_MULTICAST     32

/* Realtek PCIe MAC MMIO register offsets */
#define R8125_REG_IDR0          0x00
#define R8125_REG_IDR4          0x04
#define R8125_REG_MAR0          0x08
#define R8125_REG_MAR4          0x0C
#define R8125_REG_TNPDS_LO      0x20
#define R8125_REG_TNPDS_HI      0x24
#define R8125_REG_CR            0x37
#define R8125_REG_TPPOLL_8168   0x38
#define R8125_REG_IMR_8168      0x3C
#define R8125_REG_ISR_8168      0x3E
#define R8125_REG_TCR           0x40
#define R8125_REG_RCR           0x44
#define R8125_REG_CFG9346       0x50
#define R8125_REG_PHYAR         0x60
#define R8125_REG_PHYSTATUS     0x6C
#define R8125_REG_TPPOLL_8125   0x90
#define R8125_REG_RMS           0xDA
#define R8125_REG_CPLUS_CMD     0xE0
#define R8125_REG_RDSAR_LO      0xE4
#define R8125_REG_RDSAR_HI      0xE8
#define R8125_REG_MTPS          0xEC
#define R8125_REG_IMR0_8125     0x38
#define R8125_REG_ISR0_8125     0x3C

/* Command register (CR) bits */
#define R8125_CR_TX_ENABLE      0x04
#define R8125_CR_RX_ENABLE      0x08
#define R8125_CR_RESET          0x10

/* CFG9346 register lock/unlock */
#define R8125_CFG9346_LOCK      0x00
#define R8125_CFG9346_UNLOCK    0xC0

/* TX Poll bit (Normal Priority Queue) */
#define R8125_TPPOLL_NPQ        0x40
#define R8125_TPPOLL_NPQ_8125   0x01

/* Interrupt bits (shared lower 16 bits across 8168/8125/8126) */
#define R8125_INT_ROK           0x00000001UL
#define R8125_INT_RER           0x00000002UL
#define R8125_INT_TOK           0x00000004UL
#define R8125_INT_TER           0x00000008UL
#define R8125_INT_RDU           0x00000010UL
#define R8125_INT_LINK_CHG      0x00000020UL
#define R8125_INT_FOVW          0x00000040UL
#define R8125_INT_TDU           0x00000080UL
#define R8125_INT_MASK_DEFAULT  (R8125_INT_ROK | R8125_INT_RER | R8125_INT_TOK | \
                                 R8125_INT_TER | R8125_INT_RDU | R8125_INT_LINK_CHG)

/* Receive Configuration Register (RCR) bits */
#define R8125_RCR_AAP           0x00000001UL /* Accept All Physical (promiscuous) */
#define R8125_RCR_APM           0x00000002UL /* Accept Physical Match */
#define R8125_RCR_AM            0x00000004UL /* Accept Multicast */
#define R8125_RCR_AB            0x00000008UL /* Accept Broadcast */
#define R8125_RCR_MXDMA_UNLIM   0x00000700UL
#define R8125_RCR_RXFTH_NONE    0x0000E000UL

/* Transmit Configuration Register (TCR) bits & XID */
#define R8125_TCR_IFG_STD       0x03000000UL
#define R8125_TCR_MXDMA_UNLIM   0x00000700UL
#define R8125_TCR_XID_MASK      0x7CF00000UL

/* PHYSTATUS register bits */
#define R8125_PHY_FULL_DUPLEX   0x0001
#define R8125_PHY_LINK_UP       0x0002
#define R8125_PHY_10M           0x0004
#define R8125_PHY_100M          0x0008
#define R8125_PHY_1000M         0x0010
#define R8125_PHY_2500M         0x0400
#define R8125_PHY_5000M         0x1000

/* Descriptor flags (little-endian 16-byte DMA descriptor) */
#define R8125_DESC_OWN          0x80000000UL
#define R8125_DESC_EOR          0x40000000UL
#define R8125_DESC_FS           0x20000000UL
#define R8125_DESC_LS           0x10000000UL
#define R8125_DESC_LEN_MASK     0x00003FFFUL
#define R8125_DESC_RX_ERR       0x00200000UL

typedef enum _R8125_CHIP_FAMILY
{
    R8125ChipUnknown = 0,
    R8125Chip8136,
    R8125Chip8168,
    R8125Chip8125A,
    R8125Chip8125B,
    R8125Chip8126A,
} R8125_CHIP_FAMILY;

#pragma pack(push, 1)
typedef struct _R8125_DESC
{
    ULONG Opts1;
    ULONG Opts2;
    ULONGLONG Addr;
} R8125_DESC, *PR8125_DESC;
#pragma pack(pop)

C_ASSERT(sizeof(R8125_DESC) == 16);

typedef struct _R8125_TX_SLOT
{
    PNET_BUFFER_LIST Nbl;
    PUCHAR Buffer;
    NDIS_PHYSICAL_ADDRESS BufferPa;
    ULONG Length;
} R8125_TX_SLOT;

typedef struct _R8125_RX_SLOT
{
    PUCHAR Buffer;
    NDIS_PHYSICAL_ADDRESS BufferPa;
    PMDL Mdl;
    PNET_BUFFER_LIST Nbl;
    BOOLEAN Indicated;
} R8125_RX_SLOT;

typedef struct _R8125_ADAPTER
{
    NDIS_HANDLE MiniportHandle;
    NDIS_HANDLE InterruptHandle;
    NDIS_HANDLE DmaHandle;
    NDIS_HANDLE RxNblPool;

    NDIS_SPIN_LOCK Lock;
    NDIS_SPIN_LOCK TxLock;
    NDIS_SPIN_LOCK RxLock;

    PUCHAR MmioBase;
    ULONG MmioLength;
    R8125_CHIP_FAMILY ChipFamily;
    ULONG ChipXid;
    BOOLEAN Is8125Plus;

    UCHAR PermanentAddress[R8125_ETH_ADDR_LEN];
    UCHAR CurrentAddress[R8125_ETH_ADDR_LEN];
    UCHAR MulticastList[R8125_MAX_MULTICAST][R8125_ETH_ADDR_LEN];
    ULONG MulticastCount;
    ULONG PacketFilter;

    BOOLEAN LinkUp;
    BOOLEAN FullDuplex;
    ULONG64 LinkSpeedBps;

    volatile LONG Paused;
    volatile LONG Halting;
    volatile LONG IndicatedRxCount;

    PR8125_DESC TxRing;
    NDIS_PHYSICAL_ADDRESS TxRingPa;
    R8125_TX_SLOT TxSlots[R8125_TX_RING_SIZE];
    ULONG TxHead;
    ULONG TxTail;
    ULONG TxPending;

    PR8125_DESC RxRing;
    NDIS_PHYSICAL_ADDRESS RxRingPa;
    R8125_RX_SLOT RxSlots[R8125_RX_RING_SIZE];
    ULONG RxNext;

    ULONG64 TxOk;
    ULONG64 RxOk;
    ULONG64 TxErrors;
    ULONG64 RxErrors;
    ULONG64 RxNoBuffer;
    ULONG64 TxBytes;
    ULONG64 RxBytes;
} R8125_ADAPTER, *PR8125_ADAPTER;

/* Hardware helpers (hardware.c) */
R8125_CHIP_FAMILY R8125ClassifyChip(_In_ ULONG TcrValue);
BOOLEAN R8125Is8125Family(_In_ R8125_CHIP_FAMILY Family);
ULONG R8125EthernetCrc32(_In_reads_bytes_(Length) const UCHAR *Data, _In_ ULONG Length);
VOID R8125ComputeMulticastHash(
    _In_reads_(Count * R8125_ETH_ADDR_LEN) const UCHAR (*Addresses)[R8125_ETH_ADDR_LEN],
    _In_ ULONG Count,
    _Out_ PULONG Mar0,
    _Out_ PULONG Mar4);
VOID R8125DecodePhyStatus(
    _In_ USHORT PhyStatus,
    _In_ BOOLEAN Is8125Plus,
    _Out_ PBOOLEAN LinkUp,
    _Out_ PBOOLEAN FullDuplex,
    _Out_ PULONG64 SpeedBps);
ULONG R8125BuildRcr(_In_ ULONG PacketFilter);

NTSTATUS R8125HwReset(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwReadMac(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwProgramRings(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwApplyFilter(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwStart(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwStop(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwEnableInterrupts(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwDisableInterrupts(_Inout_ PR8125_ADAPTER Adapter);
ULONG R8125HwAckInterrupts(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwRingTxDoorbell(_Inout_ PR8125_ADAPTER Adapter);
VOID R8125HwUpdateLink(_Inout_ PR8125_ADAPTER Adapter);
