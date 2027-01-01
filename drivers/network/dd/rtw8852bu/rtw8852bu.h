/*
 * PROJECT:     LiberNT Realtek RTL8852BU/RTL8832BU Native 802.11 USB Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     RTL8852BU/RTL8832BU USB Wi-Fi 6 definitions and adapter state
 * COPYRIGHT:   Copyright 2026 LiberNT
 *              Copyright (c) 2019-2024 Realtek Corporation (BSD-3-Clause, see COPYING.rtw89)
 */

#pragma once

#include <ntddk.h>
#include <ndis.h>
#include <windot11.h>
#include <usb.h>
#include <usbdlib.h>
#include <usbioctl.h>

#define RTWU_TAG                    'U88R'
#define RTWU_ADDR_LEN               6
#define RTWU_MTU_SIZE               1500
#define RTWU_MAX_80211_FRAME        2346
#define RTWU_RX_BUFFER_SIZE         16384
#define RTWU_TX_QUEUE_DEPTH         16

/* Realtek RTL8852BU USB vendor control request (0x05) */
#define RTWU_USB_CMD_REQ            0x05
#define RTWU_USB_MAX_VENDOR_LEN     254

/* Realtek 8852B MAC registers */
#define RTWU_REG_SYS_FUNC_EN        0x0002
#define RTWU_REG_SYS_CFG1           0x00F0
#define RTWU_REG_USB_INFO           0xFE17
#define RTWU_REG_MAC_ADDR0          0x0610

/* Wi-Fi 6 AX (RTL8852B) TX/RX descriptor header sizes */
#define RTWU_TXD_BODY_LEN           24
#define RTWU_RXD_BODY_LEN           24

/* DMA channel identifiers (matching rtw8852b MAC) */
#define RTWU_DMA_CH0                0   /* AC_BE */
#define RTWU_DMA_CH1                1   /* AC_BK */
#define RTWU_DMA_CH2                2   /* AC_VI */
#define RTWU_DMA_CH3                3   /* AC_VO */
#define RTWU_DMA_CH8                8   /* Management / High */
#define RTWU_DMA_CH12               12  /* H2C / Firmware download */

/* TX descriptor DW0 fields */
#define RTWU_TXD_DW0_PKT_SIZE_MASK  0x00003FFFUL
#define RTWU_TXD_DW0_WP_OFFSET_SHIFT 24
#define RTWU_TXD_DW0_CH_DMA_SHIFT   16
#define RTWU_TXD_DW0_CH_DMA_MASK    0x000F0000UL
#define RTWU_TXD_DW0_WDINFO_EN      (1UL << 20)
#define RTWU_TXD_DW0_WD_PAGE        (1UL << 31)

/* RX descriptor DW0 fields */
#define RTWU_RXD_DW0_PKT_SIZE_MASK  0x00003FFFUL
#define RTWU_RXD_DW0_SHIFT_SHIFT    14
#define RTWU_RXD_DW0_SHIFT_MASK     0x0000C000UL
#define RTWU_RXD_DW0_DRV_INFO_SHIFT 16
#define RTWU_RXD_DW0_DRV_INFO_MASK  0x00070000UL
#define RTWU_RXD_DW0_PKT_TYPE_SHIFT 28
#define RTWU_RXD_DW0_PKT_TYPE_MASK  0xF0000000UL

#define RTWU_RX_PKT_TYPE_WIFI       0
#define RTWU_RX_PKT_TYPE_C2H        2

#define RTWU_MAX_BULK_OUT_PIPES     6

typedef enum _RTWU_PIPE_ROLE
{
    RtwuPipeUnknown = 0,
    RtwuPipeRxIn,
    RtwuPipeTxBe,
    RtwuPipeTxBk,
    RtwuPipeTxVi,
    RtwuPipeTxVo,
    RtwuPipeTxHi,
    RtwuPipeTxH2c,
} RTWU_PIPE_ROLE;

typedef struct _RTWU_USB_PIPES
{
    USBD_PIPE_HANDLE RxInPipe;
    UCHAR RxInEp;
    USBD_PIPE_HANDLE TxPipes[RTWU_MAX_BULK_OUT_PIPES];
    UCHAR TxEps[RTWU_MAX_BULK_OUT_PIPES];
    ULONG TxPipeCount;
    USBD_PIPE_HANDLE H2cPipe;
    UCHAR H2cEp;
} RTWU_USB_PIPES;

typedef struct _RTWU_RX_DESC_INFO
{
    ULONG PacketLength;
    ULONG ShiftBytes;
    ULONG DrvInfoBytes;
    UCHAR PacketType;
    ULONG PayloadOffset;
} RTWU_RX_DESC_INFO;

typedef struct _RTWU_ADAPTER
{
    NDIS_HANDLE MiniportHandle;
    PDEVICE_OBJECT PhysicalDeviceObject;
    PDEVICE_OBJECT LowerDeviceObject;
    USBD_CONFIGURATION_HANDLE ConfigurationHandle;
    PUSBD_INTERFACE_INFORMATION InterfaceInfo;
    RTWU_USB_PIPES Pipes;

    NDIS_SPIN_LOCK Lock;
    volatile LONG Paused;
    volatile LONG Halting;

    BOOLEAN HardwareReady;
    BOOLEAN RadioOn;
    BOOLEAN Connected;
    ULONG CurrentChannel;
    ULONG PacketFilter;
    ULONG OperationMode;
    DOT11_PHY_TYPE CurrentPhyType;
    DOT11_AUTH_ALGORITHM AuthAlgorithm;
    DOT11_CIPHER_ALGORITHM UnicastCipher;
    DOT11_CIPHER_ALGORITHM MulticastCipher;
    DOT11_BSS_TYPE DesiredBssType;

    UCHAR PermanentAddress[RTWU_ADDR_LEN];
    UCHAR CurrentAddress[RTWU_ADDR_LEN];

    ULONG64 TxOk;
    ULONG64 RxOk;
    ULONG64 TxError;
    ULONG64 RxError;
    ULONG64 TxBytes;
    ULONG64 RxBytes;
} RTWU_ADAPTER, *PRTWU_ADAPTER;

/* USB transport & descriptor helpers (usb.c) */
VOID RtwuEncodeVendorRegAddress(_In_ ULONG RegAddr, _Out_ PUSHORT Value, _Out_ PUSHORT Index);
RTWU_PIPE_ROLE RtwuClassifyEndpoint(_In_ UCHAR EndpointAddress, _In_ UCHAR Attributes, _In_ ULONG OutIndex);
VOID RtwuBuildTxDesc(
    _Out_writes_bytes_(RTWU_TXD_BODY_LEN) PUCHAR Desc,
    _In_ ULONG FrameLength,
    _In_ UCHAR DmaChannel,
    _In_ BOOLEAN IncludeWdInfo);
BOOLEAN RtwuParseRxDesc(
    _In_reads_bytes_(BufferLength) const UCHAR *Buffer,
    _In_ ULONG BufferLength,
    _Out_ RTWU_RX_DESC_INFO *Info);

NTSTATUS RtwuUsbSelectConfiguration(_Inout_ PRTWU_ADAPTER Adapter);
VOID RtwuUsbReleaseConfiguration(_Inout_ PRTWU_ADAPTER Adapter);
NTSTATUS RtwuUsbVendorRead(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _Out_writes_bytes_(Length) PVOID Buffer, _In_ USHORT Length);
NTSTATUS RtwuUsbVendorWrite(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_reads_bytes_(Length) const VOID *Buffer, _In_ USHORT Length);
UCHAR RtwuRead8(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr);
USHORT RtwuRead16(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr);
ULONG RtwuRead32(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr);
VOID RtwuWrite8(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ UCHAR Value);
VOID RtwuWrite16(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ USHORT Value);
VOID RtwuWrite32(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ ULONG Value);
NTSTATUS RtwuUsbBulkWriteSync(_In_ PRTWU_ADAPTER Adapter, _In_ USBD_PIPE_HANDLE Pipe, _In_reads_bytes_(Length) const VOID *Buffer, _In_ ULONG Length);

/* OID handling (oid.c) */
extern const NDIS_OID RtwuSupportedOids[];
extern const ULONG RtwuSupportedOidCount;
NDIS_STATUS NTAPI RtwuOidRequest(_In_ NDIS_HANDLE MiniportAdapterContext, _Inout_ PNDIS_OID_REQUEST Request);
