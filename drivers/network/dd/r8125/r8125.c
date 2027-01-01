/*
 * PROJECT:     LiberNT Realtek PCIe 2.5GbE/GbE NDIS 6.20 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NDIS 6.20 miniport lifecycle, datapath, interrupts, and OID handling
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "r8125.h"

#define NDEBUG
#include <debug.h>

static NDIS_HANDLE R8125MiniportDriverHandle = NULL;

static const NDIS_OID R8125SupportedOids[] =
{
    OID_GEN_SUPPORTED_LIST,
    OID_GEN_HARDWARE_STATUS,
    OID_GEN_MEDIA_SUPPORTED,
    OID_GEN_MEDIA_IN_USE,
    OID_GEN_PHYSICAL_MEDIUM,
    OID_GEN_MAXIMUM_LOOKAHEAD,
    OID_GEN_MAXIMUM_FRAME_SIZE,
    OID_GEN_LINK_SPEED,
    OID_GEN_TRANSMIT_BUFFER_SPACE,
    OID_GEN_RECEIVE_BUFFER_SPACE,
    OID_GEN_TRANSMIT_BLOCK_SIZE,
    OID_GEN_RECEIVE_BLOCK_SIZE,
    OID_GEN_VENDOR_ID,
    OID_GEN_VENDOR_DESCRIPTION,
    OID_GEN_VENDOR_DRIVER_VERSION,
    OID_GEN_CURRENT_PACKET_FILTER,
    OID_GEN_CURRENT_LOOKAHEAD,
    OID_GEN_DRIVER_VERSION,
    OID_GEN_MAXIMUM_TOTAL_SIZE,
    OID_GEN_MAC_OPTIONS,
    OID_GEN_MEDIA_CONNECT_STATUS,
    OID_GEN_MAXIMUM_SEND_PACKETS,
    OID_GEN_XMIT_OK,
    OID_GEN_RCV_OK,
    OID_GEN_XMIT_ERROR,
    OID_GEN_RCV_ERROR,
    OID_GEN_RCV_NO_BUFFER,
    OID_GEN_STATISTICS,
    OID_802_3_PERMANENT_ADDRESS,
    OID_802_3_CURRENT_ADDRESS,
    OID_802_3_MULTICAST_LIST,
    OID_802_3_MAXIMUM_LIST_SIZE,
};

static VOID
R8125IndicateLinkState(
    _In_ PR8125_ADAPTER Adapter)
{
    NDIS_LINK_STATE LinkState;
    NDIS_STATUS_INDICATION Indication;

    RtlZeroMemory(&LinkState, sizeof(LinkState));
    LinkState.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
    LinkState.Header.Revision = NDIS_LINK_STATE_REVISION_1;
    LinkState.Header.Size = NDIS_SIZEOF_LINK_STATE_REVISION_1;
    LinkState.MediaConnectState = Adapter->LinkUp ? MediaConnectStateConnected : MediaConnectStateDisconnected;
    LinkState.MediaDuplexState = Adapter->LinkUp
        ? (Adapter->FullDuplex ? MediaDuplexStateFull : MediaDuplexStateHalf)
        : MediaDuplexStateUnknown;
    LinkState.XmitLinkSpeed = Adapter->LinkUp ? Adapter->LinkSpeedBps : NDIS_LINK_SPEED_UNKNOWN;
    LinkState.RcvLinkSpeed = LinkState.XmitLinkSpeed;

    RtlZeroMemory(&Indication, sizeof(Indication));
    Indication.Header.Type = NDIS_OBJECT_TYPE_STATUS_INDICATION;
    Indication.Header.Revision = NDIS_STATUS_INDICATION_REVISION_1;
    Indication.Header.Size = NDIS_SIZEOF_STATUS_INDICATION_REVISION_1;
    Indication.SourceHandle = Adapter->MiniportHandle;
    Indication.StatusCode = NDIS_STATUS_LINK_STATE;
    Indication.StatusBuffer = &LinkState;
    Indication.StatusBufferSize = sizeof(LinkState);

    NdisMIndicateStatusEx(Adapter->MiniportHandle, &Indication);
}

static VOID
R8125FreeResources(
    _Inout_ PR8125_ADAPTER Adapter)
{
    ULONG i;

    if (Adapter->InterruptHandle)
    {
        NdisMDeregisterInterruptEx(Adapter->InterruptHandle);
        Adapter->InterruptHandle = NULL;
    }

    for (i = 0; i < R8125_RX_RING_SIZE; ++i)
    {
        if (Adapter->RxSlots[i].Nbl)
            NdisFreeNetBufferList(Adapter->RxSlots[i].Nbl);
        if (Adapter->RxSlots[i].Mdl)
            NdisFreeMdl(Adapter->RxSlots[i].Mdl);
        if (Adapter->RxSlots[i].Buffer)
        {
            NdisMFreeSharedMemory(Adapter->MiniportHandle, R8125_RX_BUFFER_SIZE, FALSE,
                                  Adapter->RxSlots[i].Buffer, Adapter->RxSlots[i].BufferPa);
        }
    }

    for (i = 0; i < R8125_TX_RING_SIZE; ++i)
    {
        if (Adapter->TxSlots[i].Buffer)
        {
            NdisMFreeSharedMemory(Adapter->MiniportHandle, R8125_RX_BUFFER_SIZE, FALSE,
                                  Adapter->TxSlots[i].Buffer, Adapter->TxSlots[i].BufferPa);
        }
    }

    if (Adapter->RxRing)
    {
        NdisMFreeSharedMemory(Adapter->MiniportHandle, sizeof(R8125_DESC) * R8125_RX_RING_SIZE, FALSE,
                              Adapter->RxRing, Adapter->RxRingPa);
        Adapter->RxRing = NULL;
    }
    if (Adapter->TxRing)
    {
        NdisMFreeSharedMemory(Adapter->MiniportHandle, sizeof(R8125_DESC) * R8125_TX_RING_SIZE, FALSE,
                              Adapter->TxRing, Adapter->TxRingPa);
        Adapter->TxRing = NULL;
    }
    if (Adapter->RxNblPool)
    {
        NdisFreeNetBufferListPool(Adapter->RxNblPool);
        Adapter->RxNblPool = NULL;
    }
    if (Adapter->DmaHandle)
    {
        NdisMDeregisterScatterGatherDma(Adapter->DmaHandle);
        Adapter->DmaHandle = NULL;
    }
    if (Adapter->MmioBase)
    {
        NdisMUnmapIoSpace(Adapter->MiniportHandle, Adapter->MmioBase, Adapter->MmioLength);
        Adapter->MmioBase = NULL;
    }

    NdisFreeSpinLock(&Adapter->Lock);
    NdisFreeSpinLock(&Adapter->TxLock);
    NdisFreeSpinLock(&Adapter->RxLock);
    NdisFreeMemory(Adapter, sizeof(*Adapter), 0);
}

static VOID
R8125CompleteTx(
    _Inout_ PR8125_ADAPTER Adapter)
{
    PNET_BUFFER_LIST CompletedHead = NULL;
    PNET_BUFFER_LIST *CompletedTail = &CompletedHead;

    NdisDprAcquireSpinLock(&Adapter->TxLock);
    while (Adapter->TxPending > 0)
    {
        ULONG Idx = Adapter->TxTail;
        ULONG Opts1 = ReadULongAcquire((const volatile ULONG *)&Adapter->TxRing[Idx].Opts1);
        PNET_BUFFER_LIST Nbl;

        if (Opts1 & R8125_DESC_OWN)
            break;

        Nbl = Adapter->TxSlots[Idx].Nbl;
        Adapter->TxSlots[Idx].Nbl = NULL;
        Adapter->TxOk++;
        Adapter->TxBytes += Adapter->TxSlots[Idx].Length;
        Adapter->TxTail = (Idx + 1) % R8125_TX_RING_SIZE;
        Adapter->TxPending--;

        if (Nbl)
        {
            NET_BUFFER_LIST_STATUS(Nbl) = NDIS_STATUS_SUCCESS;
            NET_BUFFER_LIST_NEXT_NBL(Nbl) = NULL;
            *CompletedTail = Nbl;
            CompletedTail = &NET_BUFFER_LIST_NEXT_NBL(Nbl);
        }
    }
    NdisDprReleaseSpinLock(&Adapter->TxLock);

    if (CompletedHead)
        NdisMSendNetBufferListsComplete(Adapter->MiniportHandle, CompletedHead, NDIS_SEND_COMPLETE_FLAGS_DISPATCH_LEVEL);
}

static VOID
R8125ProcessRx(
    _Inout_ PR8125_ADAPTER Adapter)
{
    PNET_BUFFER_LIST Head = NULL;
    PNET_BUFFER_LIST *Tail = &Head;
    ULONG Count = 0;

    if (InterlockedCompareExchange(&Adapter->Paused, 0, 0) != 0)
        return;

    NdisDprAcquireSpinLock(&Adapter->RxLock);
    while (Count < R8125_RX_RING_SIZE)
    {
        ULONG Idx = Adapter->RxNext;
        ULONG Opts1 = ReadULongAcquire((const volatile ULONG *)&Adapter->RxRing[Idx].Opts1);
        ULONG Length;
        PNET_BUFFER_LIST Nbl;
        PNET_BUFFER Nb;

        if (Opts1 & R8125_DESC_OWN)
            break;

        Adapter->RxNext = (Idx + 1) % R8125_RX_RING_SIZE;

        if ((Opts1 & R8125_DESC_RX_ERR) || Adapter->RxSlots[Idx].Indicated)
        {
            Adapter->RxErrors++;
            Adapter->RxRing[Idx].Opts2 = 0;
            WriteULongRelease((volatile ULONG *)&Adapter->RxRing[Idx].Opts1,
                              R8125_DESC_OWN | R8125_RX_BUFFER_SIZE |
                              ((Idx == R8125_RX_RING_SIZE - 1) ? R8125_DESC_EOR : 0));
            continue;
        }

        Length = Opts1 & R8125_DESC_LEN_MASK;
        if (Length < R8125_ETH_HEADER_LEN || Length > R8125_RX_BUFFER_SIZE)
        {
            Adapter->RxErrors++;
            Adapter->RxRing[Idx].Opts2 = 0;
            WriteULongRelease((volatile ULONG *)&Adapter->RxRing[Idx].Opts1,
                              R8125_DESC_OWN | R8125_RX_BUFFER_SIZE |
                              ((Idx == R8125_RX_RING_SIZE - 1) ? R8125_DESC_EOR : 0));
            continue;
        }
        /* Strip 4-byte Ethernet FCS if included by MAC */
        if (Length > R8125_ETH_HEADER_LEN + 4)
            Length -= 4;

        Nbl = Adapter->RxSlots[Idx].Nbl;
        Nb = NET_BUFFER_LIST_FIRST_NB(Nbl);
        NET_BUFFER_DATA_OFFSET(Nb) = 0;
        NET_BUFFER_DATA_LENGTH(Nb) = Length;
        NET_BUFFER_LIST_NEXT_NBL(Nbl) = NULL;
        Nbl->MiniportReserved[0] = (PVOID)(ULONG_PTR)Idx;
        Adapter->RxSlots[Idx].Indicated = TRUE;
        Adapter->RxOk++;
        Adapter->RxBytes += Length;
        InterlockedIncrement(&Adapter->IndicatedRxCount);

        *Tail = Nbl;
        Tail = &NET_BUFFER_LIST_NEXT_NBL(Nbl);
        Count++;
    }
    NdisDprReleaseSpinLock(&Adapter->RxLock);

    if (Head)
    {
        NdisMIndicateReceiveNetBufferLists(Adapter->MiniportHandle, Head, NDIS_DEFAULT_PORT_NUMBER,
                                           Count, NDIS_RECEIVE_FLAGS_DISPATCH_LEVEL);
    }
}

static BOOLEAN NTAPI
R8125Interrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _Out_ PBOOLEAN QueueDefaultInterruptDpc,
    _Out_ PULONG TargetProcessors)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportInterruptContext;
    ULONG Isr;

    *QueueDefaultInterruptDpc = FALSE;
    *TargetProcessors = 0;

    if (InterlockedCompareExchange(&Adapter->Halting, 0, 0) != 0)
        return FALSE;

    Isr = R8125HwAckInterrupts(Adapter);
    if ((Isr & R8125_INT_MASK_DEFAULT) == 0)
        return FALSE;

    R8125HwDisableInterrupts(Adapter);
    *QueueDefaultInterruptDpc = TRUE;
    return TRUE;
}

static VOID NTAPI
R8125InterruptDpc(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ PVOID MiniportDpcContext,
    _In_ PVOID ReceiveThrottleParameters,
    _In_ PVOID NdisReserved2)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportInterruptContext;
    BOOLEAN PrevLink = Adapter->LinkUp;
    ULONG64 PrevSpeed = Adapter->LinkSpeedBps;

    UNREFERENCED_PARAMETER(MiniportDpcContext);
    UNREFERENCED_PARAMETER(ReceiveThrottleParameters);
    UNREFERENCED_PARAMETER(NdisReserved2);

    if (InterlockedCompareExchange(&Adapter->Halting, 0, 0) != 0)
        return;

    R8125CompleteTx(Adapter);
    R8125ProcessRx(Adapter);

    R8125HwUpdateLink(Adapter);
    if (Adapter->LinkUp != PrevLink || Adapter->LinkSpeedBps != PrevSpeed)
        R8125IndicateLinkState(Adapter);

    R8125HwEnableInterrupts(Adapter);
}

static VOID NTAPI
R8125DisableInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext)
{
    R8125HwDisableInterrupts((PR8125_ADAPTER)MiniportInterruptContext);
}

static VOID NTAPI
R8125EnableInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext)
{
    R8125HwEnableInterrupts((PR8125_ADAPTER)MiniportInterruptContext);
}

static VOID NTAPI
R8125ProcessSgList(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PVOID Reserved,
    _In_ PSCATTER_GATHER_LIST Sgl,
    _In_ PVOID Context)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(Reserved);
    UNREFERENCED_PARAMETER(Sgl);
    UNREFERENCED_PARAMETER(Context);
}

static NDIS_STATUS
R8125CopyNetBuffer(
    _In_ PNET_BUFFER Nb,
    _Out_writes_bytes_(MaxLen) PUCHAR Dst,
    _In_ ULONG MaxLen,
    _Out_ PULONG OutLen)
{
    ULONG Remaining = NET_BUFFER_DATA_LENGTH(Nb);
    PMDL Mdl = NET_BUFFER_CURRENT_MDL(Nb);
    ULONG MdlOffset = NET_BUFFER_CURRENT_MDL_OFFSET(Nb);
    ULONG Copied = 0;

    if (Remaining == 0 || Remaining > MaxLen)
        return NDIS_STATUS_INVALID_LENGTH;

    while (Remaining > 0 && Mdl != NULL)
    {
        ULONG Avail = MmGetMdlByteCount(Mdl);
        if (MdlOffset >= Avail)
        {
            MdlOffset -= Avail;
            Mdl = Mdl->Next;
            continue;
        }
        ULONG Chunk = min(Remaining, Avail - MdlOffset);
        PUCHAR Src = (PUCHAR)MmGetSystemAddressForMdlSafe(Mdl, NormalPagePriority | MdlMappingNoExecute);
        if (!Src)
            return NDIS_STATUS_RESOURCES;
        RtlCopyMemory(Dst + Copied, Src + MdlOffset, Chunk);
        Copied += Chunk;
        Remaining -= Chunk;
        MdlOffset = 0;
        Mdl = Mdl->Next;
    }

    if (Remaining != 0)
        return NDIS_STATUS_INVALID_PACKET;

    *OutLen = Copied;
    return NDIS_STATUS_SUCCESS;
}

static VOID NTAPI
R8125SendNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ NDIS_PORT_NUMBER PortNumber,
    _In_ ULONG SendFlags)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;
    PNET_BUFFER_LIST Current = NetBufferLists;
    PNET_BUFFER_LIST FailedHead = NULL;
    PNET_BUFFER_LIST *FailedTail = &FailedHead;
    BOOLEAN DispatchLevel = NDIS_TEST_SEND_AT_DISPATCH_LEVEL(SendFlags);
    BOOLEAN Submitted = FALSE;

    UNREFERENCED_PARAMETER(PortNumber);

    while (Current)
    {
        PNET_BUFFER_LIST Next = NET_BUFFER_LIST_NEXT_NBL(Current);
        PNET_BUFFER Nb = NET_BUFFER_LIST_FIRST_NB(Current);
        NDIS_STATUS Status = NDIS_STATUS_SUCCESS;

        NET_BUFFER_LIST_NEXT_NBL(Current) = NULL;
        if (InterlockedCompareExchange(&Adapter->Paused, 0, 0) != 0 ||
            InterlockedCompareExchange(&Adapter->Halting, 0, 0) != 0)
        {
            Status = NDIS_STATUS_PAUSED;
        }
        else if (!Nb)
        {
            Status = NDIS_STATUS_INVALID_PACKET;
        }
        else
        {
            if (DispatchLevel)
                NdisDprAcquireSpinLock(&Adapter->TxLock);
            else
                NdisAcquireSpinLock(&Adapter->TxLock);

            if (Adapter->TxPending >= R8125_TX_RING_SIZE - 1)
            {
                Status = NDIS_STATUS_RESOURCES;
            }
            else
            {
                ULONG Idx = Adapter->TxHead;
                ULONG Length = 0;

                Status = R8125CopyNetBuffer(Nb, Adapter->TxSlots[Idx].Buffer, R8125_RX_BUFFER_SIZE, &Length);
                if (Status == NDIS_STATUS_SUCCESS)
                {
                    if (Length < 60)
                    {
                        RtlZeroMemory(Adapter->TxSlots[Idx].Buffer + Length, 60 - Length);
                        Length = 60;
                    }
                    Adapter->TxSlots[Idx].Nbl = Current;
                    Adapter->TxSlots[Idx].Length = Length;
                    Adapter->TxRing[Idx].Addr = (ULONGLONG)Adapter->TxSlots[Idx].BufferPa.QuadPart;
                    Adapter->TxRing[Idx].Opts2 = 0;
                    WriteULongRelease((volatile ULONG *)&Adapter->TxRing[Idx].Opts1,
                                      R8125_DESC_OWN | R8125_DESC_FS | R8125_DESC_LS |
                                      ((Idx == R8125_TX_RING_SIZE - 1) ? R8125_DESC_EOR : 0) |
                                      (Length & R8125_DESC_LEN_MASK));
                    Adapter->TxHead = (Idx + 1) % R8125_TX_RING_SIZE;
                    Adapter->TxPending++;
                    Submitted = TRUE;
                }
            }

            if (DispatchLevel)
                NdisDprReleaseSpinLock(&Adapter->TxLock);
            else
                NdisReleaseSpinLock(&Adapter->TxLock);
        }

        if (Status != NDIS_STATUS_SUCCESS)
        {
            Adapter->TxErrors++;
            NET_BUFFER_LIST_STATUS(Current) = Status;
            *FailedTail = Current;
            FailedTail = &NET_BUFFER_LIST_NEXT_NBL(Current);
        }

        Current = Next;
    }

    if (Submitted)
        R8125HwRingTxDoorbell(Adapter);

    if (FailedHead)
    {
        NdisMSendNetBufferListsComplete(Adapter->MiniportHandle, FailedHead,
                                        DispatchLevel ? NDIS_SEND_COMPLETE_FLAGS_DISPATCH_LEVEL : 0);
    }
}

static VOID NTAPI
R8125ReturnNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ ULONG ReturnFlags)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;
    BOOLEAN DispatchLevel = NDIS_TEST_RETURN_AT_DISPATCH_LEVEL(ReturnFlags);

    if (DispatchLevel)
        NdisDprAcquireSpinLock(&Adapter->RxLock);
    else
        NdisAcquireSpinLock(&Adapter->RxLock);

    while (NetBufferLists)
    {
        PNET_BUFFER_LIST Next = NET_BUFFER_LIST_NEXT_NBL(NetBufferLists);
        ULONG Idx = (ULONG)(ULONG_PTR)NetBufferLists->MiniportReserved[0];

        ASSERT(Idx < R8125_RX_RING_SIZE);
        Adapter->RxSlots[Idx].Indicated = FALSE;
        Adapter->RxRing[Idx].Opts2 = 0;
        WriteULongRelease((volatile ULONG *)&Adapter->RxRing[Idx].Opts1,
                          R8125_DESC_OWN | R8125_RX_BUFFER_SIZE |
                          ((Idx == R8125_RX_RING_SIZE - 1) ? R8125_DESC_EOR : 0));
        InterlockedDecrement(&Adapter->IndicatedRxCount);
        NetBufferLists = Next;
    }

    if (DispatchLevel)
        NdisDprReleaseSpinLock(&Adapter->RxLock);
    else
        NdisReleaseSpinLock(&Adapter->RxLock);
}

static NDIS_STATUS
R8125QueryOid(
    _In_ PR8125_ADAPTER Adapter,
    _Inout_ PNDIS_OID_REQUEST Request)
{
    ULONG Value = 0;
    ULONG64 Counter64 = 0;
    const VOID *Src = &Value;
    ULONG Len = sizeof(Value);
    NDIS_STATISTICS_INFO Stats;
    static const CHAR Description[] = "Realtek PCIe 2.5GbE Family Controller";

    switch (Request->DATA.QUERY_INFORMATION.Oid)
    {
        case OID_GEN_SUPPORTED_LIST:
            Src = R8125SupportedOids;
            Len = sizeof(R8125SupportedOids);
            break;
        case OID_GEN_HARDWARE_STATUS:
            Value = NdisHardwareStatusReady;
            break;
        case OID_GEN_MEDIA_SUPPORTED:
        case OID_GEN_MEDIA_IN_USE:
            Value = NdisMedium802_3;
            break;
        case OID_GEN_PHYSICAL_MEDIUM:
            Value = NdisPhysicalMedium802_3;
            break;
        case OID_GEN_MAXIMUM_LOOKAHEAD:
        case OID_GEN_CURRENT_LOOKAHEAD:
        case OID_GEN_MAXIMUM_FRAME_SIZE:
            Value = R8125_MAX_MTU;
            break;
        case OID_GEN_MAXIMUM_TOTAL_SIZE:
        case OID_GEN_TRANSMIT_BLOCK_SIZE:
        case OID_GEN_RECEIVE_BLOCK_SIZE:
            Value = R8125_MAX_FRAME_SIZE;
            break;
        case OID_GEN_TRANSMIT_BUFFER_SPACE:
            Value = R8125_RX_BUFFER_SIZE * R8125_TX_RING_SIZE;
            break;
        case OID_GEN_RECEIVE_BUFFER_SPACE:
            Value = R8125_RX_BUFFER_SIZE * R8125_RX_RING_SIZE;
            break;
        case OID_GEN_LINK_SPEED:
            Value = (ULONG)(Adapter->LinkSpeedBps / 100ULL);
            break;
        case OID_GEN_VENDOR_ID:
            Value = ((ULONG)Adapter->PermanentAddress[0] << 16) |
                    ((ULONG)Adapter->PermanentAddress[1] << 8) |
                    Adapter->PermanentAddress[2];
            break;
        case OID_GEN_VENDOR_DESCRIPTION:
            Src = Description;
            Len = sizeof(Description);
            break;
        case OID_GEN_VENDOR_DRIVER_VERSION:
            Value = 0x00010000UL;
            break;
        case OID_GEN_DRIVER_VERSION:
            Value = (6 << 8) | 20;
            Len = sizeof(USHORT);
            break;
        case OID_GEN_CURRENT_PACKET_FILTER:
            Value = Adapter->PacketFilter;
            break;
        case OID_GEN_MAC_OPTIONS:
            Value = NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA |
                    NDIS_MAC_OPTION_TRANSFERS_NOT_PEND |
                    NDIS_MAC_OPTION_NO_LOOPBACK;
            break;
        case OID_GEN_MEDIA_CONNECT_STATUS:
            Value = Adapter->LinkUp ? NdisMediaStateConnected : NdisMediaStateDisconnected;
            break;
        case OID_GEN_MAXIMUM_SEND_PACKETS:
            Value = R8125_TX_RING_SIZE;
            break;
        case OID_GEN_XMIT_OK:
            Counter64 = Adapter->TxOk;
            Src = &Counter64;
            Len = Request->DATA.QUERY_INFORMATION.InformationBufferLength >= sizeof(ULONG64) ? sizeof(ULONG64) : sizeof(ULONG);
            break;
        case OID_GEN_RCV_OK:
            Counter64 = Adapter->RxOk;
            Src = &Counter64;
            Len = Request->DATA.QUERY_INFORMATION.InformationBufferLength >= sizeof(ULONG64) ? sizeof(ULONG64) : sizeof(ULONG);
            break;
        case OID_GEN_XMIT_ERROR:
            Counter64 = Adapter->TxErrors;
            Src = &Counter64;
            Len = Request->DATA.QUERY_INFORMATION.InformationBufferLength >= sizeof(ULONG64) ? sizeof(ULONG64) : sizeof(ULONG);
            break;
        case OID_GEN_RCV_ERROR:
            Counter64 = Adapter->RxErrors;
            Src = &Counter64;
            Len = Request->DATA.QUERY_INFORMATION.InformationBufferLength >= sizeof(ULONG64) ? sizeof(ULONG64) : sizeof(ULONG);
            break;
        case OID_GEN_RCV_NO_BUFFER:
            Counter64 = Adapter->RxNoBuffer;
            Src = &Counter64;
            Len = Request->DATA.QUERY_INFORMATION.InformationBufferLength >= sizeof(ULONG64) ? sizeof(ULONG64) : sizeof(ULONG);
            break;
        case OID_GEN_STATISTICS:
            RtlZeroMemory(&Stats, sizeof(Stats));
            Stats.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
            Stats.Header.Revision = NDIS_STATISTICS_INFO_REVISION_1;
            Stats.Header.Size = NDIS_SIZEOF_STATISTICS_INFO_REVISION_1;
            Stats.SupportedStatistics = NDIS_STATISTICS_FLAGS_VALID_BYTES_RCV |
                                        NDIS_STATISTICS_FLAGS_VALID_BYTES_XMIT |
                                        NDIS_STATISTICS_FLAGS_VALID_RCV_ERROR |
                                        NDIS_STATISTICS_FLAGS_VALID_XMIT_ERROR |
                                        NDIS_STATISTICS_FLAGS_VALID_DIRECTED_FRAMES_RCV |
                                        NDIS_STATISTICS_FLAGS_VALID_DIRECTED_FRAMES_XMIT;
            Stats.ifHCInOctets = Adapter->RxBytes;
            Stats.ifHCInUcastPkts = Adapter->RxOk;
            Stats.ifInErrors = Adapter->RxErrors;
            Stats.ifHCOutOctets = Adapter->TxBytes;
            Stats.ifHCOutUcastPkts = Adapter->TxOk;
            Stats.ifOutErrors = Adapter->TxErrors;
            Src = &Stats;
            Len = sizeof(Stats);
            break;
        case OID_802_3_PERMANENT_ADDRESS:
            Src = Adapter->PermanentAddress;
            Len = R8125_ETH_ADDR_LEN;
            break;
        case OID_802_3_CURRENT_ADDRESS:
            Src = Adapter->CurrentAddress;
            Len = R8125_ETH_ADDR_LEN;
            break;
        case OID_802_3_MULTICAST_LIST:
            Src = Adapter->MulticastList;
            Len = Adapter->MulticastCount * R8125_ETH_ADDR_LEN;
            break;
        case OID_802_3_MAXIMUM_LIST_SIZE:
            Value = R8125_MAX_MULTICAST;
            break;
        default:
            return NDIS_STATUS_NOT_SUPPORTED;
    }

    if (Request->DATA.QUERY_INFORMATION.InformationBufferLength < Len)
    {
        Request->DATA.QUERY_INFORMATION.BytesNeeded = Len;
        return NDIS_STATUS_BUFFER_TOO_SHORT;
    }

    if (Len > 0)
        RtlCopyMemory(Request->DATA.QUERY_INFORMATION.InformationBuffer, Src, Len);
    Request->DATA.QUERY_INFORMATION.BytesWritten = Len;
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS
R8125SetOid(
    _Inout_ PR8125_ADAPTER Adapter,
    _Inout_ PNDIS_OID_REQUEST Request)
{
    ULONG Len = Request->DATA.SET_INFORMATION.InformationBufferLength;
    PVOID Buf = Request->DATA.SET_INFORMATION.InformationBuffer;

    switch (Request->DATA.SET_INFORMATION.Oid)
    {
        case OID_GEN_CURRENT_PACKET_FILTER:
            if (Len < sizeof(ULONG))
            {
                Request->DATA.SET_INFORMATION.BytesNeeded = sizeof(ULONG);
                return NDIS_STATUS_INVALID_LENGTH;
            }
            NdisAcquireSpinLock(&Adapter->Lock);
            Adapter->PacketFilter = *(PULONG)Buf;
            R8125HwApplyFilter(Adapter);
            NdisReleaseSpinLock(&Adapter->Lock);
            Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
            return NDIS_STATUS_SUCCESS;

        case OID_GEN_CURRENT_LOOKAHEAD:
            if (Len < sizeof(ULONG))
                return NDIS_STATUS_INVALID_LENGTH;
            Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
            return NDIS_STATUS_SUCCESS;

        case OID_802_3_MULTICAST_LIST:
            if ((Len % R8125_ETH_ADDR_LEN) != 0)
                return NDIS_STATUS_INVALID_LENGTH;
            if (Len / R8125_ETH_ADDR_LEN > R8125_MAX_MULTICAST)
                return NDIS_STATUS_MULTICAST_FULL;
            NdisAcquireSpinLock(&Adapter->Lock);
            Adapter->MulticastCount = Len / R8125_ETH_ADDR_LEN;
            if (Len > 0)
                RtlCopyMemory(Adapter->MulticastList, Buf, Len);
            R8125HwApplyFilter(Adapter);
            NdisReleaseSpinLock(&Adapter->Lock);
            Request->DATA.SET_INFORMATION.BytesRead = Len;
            return NDIS_STATUS_SUCCESS;

        default:
            return NDIS_STATUS_NOT_SUPPORTED;
    }
}

static NDIS_STATUS NTAPI
R8125OidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _Inout_ PNDIS_OID_REQUEST Request)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;

    if (Request->RequestType == NdisRequestQueryInformation ||
        Request->RequestType == NdisRequestQueryStatistics)
        return R8125QueryOid(Adapter, Request);

    if (Request->RequestType == NdisRequestSetInformation)
        return R8125SetOid(Adapter, Request);

    return NDIS_STATUS_NOT_SUPPORTED;
}

static VOID NTAPI
R8125CancelOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PVOID RequestId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(RequestId);
}

static VOID NTAPI
R8125CancelSend(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PVOID CancelId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(CancelId);
}

static NDIS_STATUS NTAPI
R8125Pause(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_MINIPORT_PAUSE_PARAMETERS PauseParameters)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;

    UNREFERENCED_PARAMETER(PauseParameters);
    InterlockedExchange(&Adapter->Paused, 1);
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS NTAPI
R8125Restart(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_MINIPORT_RESTART_PARAMETERS RestartParameters)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;

    UNREFERENCED_PARAMETER(RestartParameters);
    InterlockedExchange(&Adapter->Paused, 0);
    return NDIS_STATUS_SUCCESS;
}

static VOID NTAPI
R8125HaltEx(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ NDIS_HALT_ACTION HaltAction)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;

    UNREFERENCED_PARAMETER(HaltAction);
    InterlockedExchange(&Adapter->Halting, 1);
    InterlockedExchange(&Adapter->Paused, 1);
    if (Adapter->MmioBase)
    {
        R8125HwDisableInterrupts(Adapter);
        R8125HwStop(Adapter);
    }
    R8125FreeResources(Adapter);
}

static VOID NTAPI
R8125ShutdownEx(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ NDIS_SHUTDOWN_ACTION ShutdownAction)
{
    PR8125_ADAPTER Adapter = (PR8125_ADAPTER)MiniportAdapterContext;

    UNREFERENCED_PARAMETER(ShutdownAction);
    InterlockedExchange(&Adapter->Halting, 1);
    if (Adapter->MmioBase)
    {
        R8125HwDisableInterrupts(Adapter);
        R8125HwStop(Adapter);
    }
}

static VOID NTAPI
R8125DevicePnPEventNotify(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_DEVICE_PNP_EVENT NetDevicePnPEvent)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(NetDevicePnPEvent);
}

static NDIS_STATUS NTAPI
R8125InitializeEx(
    _In_ NDIS_HANDLE MiniportAdapterHandle,
    _In_ NDIS_HANDLE MiniportDriverContext,
    _In_ PNDIS_MINIPORT_INIT_PARAMETERS MiniportInitParameters)
{
    PR8125_ADAPTER Adapter;
    NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES RegAttrs;
    NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES GenAttrs;
    NDIS_SG_DMA_DESCRIPTION DmaDesc;
    NDIS_MINIPORT_INTERRUPT_CHARACTERISTICS IntChars;
    NET_BUFFER_LIST_POOL_PARAMETERS PoolParams;
    PCM_PARTIAL_RESOURCE_LIST Resources;
    NDIS_PHYSICAL_ADDRESS MmioPa = { { 0, 0 } };
    ULONG MmioLen = 0;
    NDIS_STATUS Status;
    ULONG i;

    UNREFERENCED_PARAMETER(MiniportDriverContext);

    Adapter = (PR8125_ADAPTER)NdisAllocateMemoryWithTagPriority(
        MiniportAdapterHandle, sizeof(*Adapter), R8125_TAG, NormalPoolPriority);
    if (!Adapter)
        return NDIS_STATUS_RESOURCES;

    RtlZeroMemory(Adapter, sizeof(*Adapter));
    Adapter->MiniportHandle = MiniportAdapterHandle;
    NdisAllocateSpinLock(&Adapter->Lock);
    NdisAllocateSpinLock(&Adapter->TxLock);
    NdisAllocateSpinLock(&Adapter->RxLock);

    RtlZeroMemory(&RegAttrs, sizeof(RegAttrs));
    RegAttrs.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES;
    RegAttrs.Header.Revision = NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    RegAttrs.Header.Size = NDIS_SIZEOF_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    RegAttrs.MiniportAdapterContext = Adapter;
    RegAttrs.AttributeFlags = NDIS_MINIPORT_ATTRIBUTES_HARDWARE_DEVICE |
                              NDIS_MINIPORT_ATTRIBUTES_BUS_MASTER |
                              NDIS_MINIPORT_ATTRIBUTES_SURPRISE_REMOVE_OK;
    RegAttrs.CheckForHangTimeInSeconds = 0;
    RegAttrs.InterfaceType = NdisInterfacePci;

    Status = NdisMSetMiniportAttributes(MiniportAdapterHandle, (PNDIS_MINIPORT_ADAPTER_ATTRIBUTES)&RegAttrs);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    Resources = MiniportInitParameters->AllocatedResources;
    if (Resources)
    {
        for (i = 0; i < Resources->Count; ++i)
        {
            PCM_PARTIAL_RESOURCE_DESCRIPTOR Desc = &Resources->PartialDescriptors[i];
            if (Desc->Type == CmResourceTypeMemory && Desc->u.Memory.Length >= 0x100)
            {
                /* Prefer the first MMIO register BAR (>= 4 KB) over MSI-X table BAR */
                if (MmioLen == 0 || Desc->u.Memory.Length >= 0x1000)
                {
                    MmioPa = Desc->u.Memory.Start;
                    MmioLen = Desc->u.Memory.Length;
                    if (MmioLen >= 0x1000 && MmioLen <= 0x10000)
                        break;
                }
            }
        }
    }

    if (MmioLen == 0)
    {
        Status = NDIS_STATUS_RESOURCE_CONFLICT;
        goto Fail;
    }

    Status = NdisMMapIoSpace((PVOID *)&Adapter->MmioBase, MiniportAdapterHandle, MmioPa, MmioLen);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;
    Adapter->MmioLength = MmioLen;

    Adapter->ChipXid = READ_REGISTER_ULONG((PULONG)(Adapter->MmioBase + R8125_REG_TCR));
    Adapter->ChipFamily = R8125ClassifyChip(Adapter->ChipXid);
    Adapter->Is8125Plus = R8125Is8125Family(Adapter->ChipFamily);

    R8125HwDisableInterrupts(Adapter);
    if (!NT_SUCCESS(R8125HwReset(Adapter)))
    {
        Status = NDIS_STATUS_HARD_ERRORS;
        goto Fail;
    }
    R8125HwReadMac(Adapter);
    R8125HwUpdateLink(Adapter);

    RtlZeroMemory(&DmaDesc, sizeof(DmaDesc));
    DmaDesc.Header.Type = NDIS_OBJECT_TYPE_SG_DMA_DESCRIPTION;
    DmaDesc.Header.Revision = NDIS_SG_DMA_DESCRIPTION_REVISION_1;
    DmaDesc.Header.Size = NDIS_SIZEOF_SG_DMA_DESCRIPTION_REVISION_1;
    DmaDesc.Flags = NDIS_SG_DMA_64_BIT_ADDRESS;
    DmaDesc.MaximumPhysicalMapping = R8125_RX_BUFFER_SIZE;
    DmaDesc.ProcessSGListHandler = R8125ProcessSgList;

    Status = NdisMRegisterScatterGatherDma(MiniportAdapterHandle, &DmaDesc, &Adapter->DmaHandle);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    RtlZeroMemory(&PoolParams, sizeof(PoolParams));
    PoolParams.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
    PoolParams.Header.Revision = NET_BUFFER_LIST_POOL_PARAMETERS_REVISION_1;
    PoolParams.Header.Size = NDIS_SIZEOF_NET_BUFFER_LIST_POOL_PARAMETERS_REVISION_1;
    PoolParams.ProtocolId = NDIS_PROTOCOL_ID_DEFAULT;
    PoolParams.fAllocateNetBuffer = TRUE;
    PoolParams.PoolTag = R8125_TAG;
    Adapter->RxNblPool = NdisAllocateNetBufferListPool(MiniportAdapterHandle, &PoolParams);
    if (!Adapter->RxNblPool)
    {
        Status = NDIS_STATUS_RESOURCES;
        goto Fail;
    }

    NdisMAllocateSharedMemory(MiniportAdapterHandle, sizeof(R8125_DESC) * R8125_TX_RING_SIZE,
                              FALSE, (PVOID *)&Adapter->TxRing, &Adapter->TxRingPa);
    NdisMAllocateSharedMemory(MiniportAdapterHandle, sizeof(R8125_DESC) * R8125_RX_RING_SIZE,
                              FALSE, (PVOID *)&Adapter->RxRing, &Adapter->RxRingPa);
    if (!Adapter->TxRing || !Adapter->RxRing)
    {
        Status = NDIS_STATUS_RESOURCES;
        goto Fail;
    }
    RtlZeroMemory(Adapter->TxRing, sizeof(R8125_DESC) * R8125_TX_RING_SIZE);
    RtlZeroMemory(Adapter->RxRing, sizeof(R8125_DESC) * R8125_RX_RING_SIZE);

    for (i = 0; i < R8125_TX_RING_SIZE; ++i)
    {
        NdisMAllocateSharedMemory(MiniportAdapterHandle, R8125_RX_BUFFER_SIZE, FALSE,
                                  (PVOID *)&Adapter->TxSlots[i].Buffer, &Adapter->TxSlots[i].BufferPa);
        if (!Adapter->TxSlots[i].Buffer)
        {
            Status = NDIS_STATUS_RESOURCES;
            goto Fail;
        }
    }

    for (i = 0; i < R8125_RX_RING_SIZE; ++i)
    {
        NdisMAllocateSharedMemory(MiniportAdapterHandle, R8125_RX_BUFFER_SIZE, FALSE,
                                  (PVOID *)&Adapter->RxSlots[i].Buffer, &Adapter->RxSlots[i].BufferPa);
        if (!Adapter->RxSlots[i].Buffer)
        {
            Status = NDIS_STATUS_RESOURCES;
            goto Fail;
        }
        Adapter->RxSlots[i].Mdl = NdisAllocateMdl(MiniportAdapterHandle, Adapter->RxSlots[i].Buffer, R8125_RX_BUFFER_SIZE);
        if (!Adapter->RxSlots[i].Mdl)
        {
            Status = NDIS_STATUS_RESOURCES;
            goto Fail;
        }
        Adapter->RxSlots[i].Nbl = NdisAllocateNetBufferAndNetBufferList(
            Adapter->RxNblPool, 0, 0, Adapter->RxSlots[i].Mdl, 0, 0);
        if (!Adapter->RxSlots[i].Nbl)
        {
            Status = NDIS_STATUS_RESOURCES;
            goto Fail;
        }
        Adapter->RxSlots[i].Nbl->SourceHandle = MiniportAdapterHandle;
        Adapter->RxRing[i].Addr = (ULONGLONG)Adapter->RxSlots[i].BufferPa.QuadPart;
        Adapter->RxRing[i].Opts2 = 0;
        Adapter->RxRing[i].Opts1 = R8125_DESC_OWN | R8125_RX_BUFFER_SIZE |
                                   ((i == R8125_RX_RING_SIZE - 1) ? R8125_DESC_EOR : 0);
    }

    RtlZeroMemory(&GenAttrs, sizeof(GenAttrs));
    GenAttrs.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES;
    GenAttrs.Header.Revision = NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES_REVISION_2;
    GenAttrs.Header.Size = NDIS_SIZEOF_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES_REVISION_2;
    GenAttrs.MediaType = NdisMedium802_3;
    GenAttrs.PhysicalMediumType = NdisPhysicalMedium802_3;
    GenAttrs.MtuSize = R8125_MAX_MTU;
    GenAttrs.MaxXmitLinkSpeed = Adapter->ChipFamily == R8125Chip8126A ? 5000000000ULL :
                                (Adapter->Is8125Plus ? 2500000000ULL : 1000000000ULL);
    GenAttrs.MaxRcvLinkSpeed = GenAttrs.MaxXmitLinkSpeed;
    GenAttrs.XmitLinkSpeed = Adapter->LinkUp ? Adapter->LinkSpeedBps : NDIS_LINK_SPEED_UNKNOWN;
    GenAttrs.RcvLinkSpeed = GenAttrs.XmitLinkSpeed;
    GenAttrs.MediaConnectState = Adapter->LinkUp ? MediaConnectStateConnected : MediaConnectStateDisconnected;
    GenAttrs.MediaDuplexState = Adapter->LinkUp
        ? (Adapter->FullDuplex ? MediaDuplexStateFull : MediaDuplexStateHalf)
        : MediaDuplexStateUnknown;
    GenAttrs.LookaheadSize = R8125_MAX_MTU;
    GenAttrs.MacOptions = NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA |
                          NDIS_MAC_OPTION_TRANSFERS_NOT_PEND |
                          NDIS_MAC_OPTION_NO_LOOPBACK;
    GenAttrs.SupportedPacketFilters = NDIS_PACKET_TYPE_DIRECTED | NDIS_PACKET_TYPE_MULTICAST |
                                      NDIS_PACKET_TYPE_ALL_MULTICAST | NDIS_PACKET_TYPE_BROADCAST |
                                      NDIS_PACKET_TYPE_PROMISCUOUS;
    GenAttrs.MaxMulticastListSize = R8125_MAX_MULTICAST;
    GenAttrs.MacAddressLength = R8125_ETH_ADDR_LEN;
    RtlCopyMemory(GenAttrs.PermanentMacAddress, Adapter->PermanentAddress, R8125_ETH_ADDR_LEN);
    RtlCopyMemory(GenAttrs.CurrentMacAddress, Adapter->CurrentAddress, R8125_ETH_ADDR_LEN);
    GenAttrs.AccessType = NET_IF_ACCESS_BROADCAST;
    GenAttrs.DirectionType = NET_IF_DIRECTION_SENDRECEIVE;
    GenAttrs.ConnectionType = NET_IF_CONNECTION_DEDICATED;
    GenAttrs.IfType = IF_TYPE_ETHERNET_CSMACD;
    GenAttrs.IfConnectorPresent = TRUE;
    GenAttrs.SupportedOidList = (PNDIS_OID)R8125SupportedOids;
    GenAttrs.SupportedOidListLength = sizeof(R8125SupportedOids);

    Status = NdisMSetMiniportAttributes(MiniportAdapterHandle, (PNDIS_MINIPORT_ADAPTER_ATTRIBUTES)&GenAttrs);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    RtlZeroMemory(&IntChars, sizeof(IntChars));
    IntChars.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT;
    IntChars.Header.Revision = NDIS_MINIPORT_INTERRUPT_REVISION_1;
    IntChars.Header.Size = NDIS_SIZEOF_MINIPORT_INTERRUPT_CHARACTERISTICS_REVISION_1;
    IntChars.InterruptHandler = R8125Interrupt;
    IntChars.InterruptDpcHandler = R8125InterruptDpc;
    IntChars.DisableInterruptHandler = R8125DisableInterrupt;
    IntChars.EnableInterruptHandler = R8125EnableInterrupt;

    Status = NdisMRegisterInterruptEx(MiniportAdapterHandle, Adapter, &IntChars, &Adapter->InterruptHandle);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    R8125HwProgramRings(Adapter);
    R8125HwApplyFilter(Adapter);
    R8125HwStart(Adapter);
    R8125HwEnableInterrupts(Adapter);

    return NDIS_STATUS_SUCCESS;

Fail:
    R8125FreeResources(Adapter);
    return Status;
}

static VOID NTAPI
R8125Unload(
    _In_ PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);
    if (R8125MiniportDriverHandle)
    {
        NdisMDeregisterMiniportDriver(R8125MiniportDriverHandle);
        R8125MiniportDriverHandle = NULL;
    }
}

NTSTATUS NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS Chars;

    RtlZeroMemory(&Chars, sizeof(Chars));
    Chars.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    Chars.Header.Revision = NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Chars.Header.Size = NDIS_SIZEOF_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Chars.MajorNdisVersion = 6;
    Chars.MinorNdisVersion = 20;
    Chars.MajorDriverVersion = 1;
    Chars.MinorDriverVersion = 0;
    Chars.InitializeHandlerEx = R8125InitializeEx;
    Chars.HaltHandlerEx = R8125HaltEx;
    Chars.UnloadHandler = R8125Unload;
    Chars.PauseHandler = R8125Pause;
    Chars.RestartHandler = R8125Restart;
    Chars.OidRequestHandler = R8125OidRequest;
    Chars.CancelOidRequestHandler = R8125CancelOidRequest;
    Chars.SendNetBufferListsHandler = R8125SendNetBufferLists;
    Chars.ReturnNetBufferListsHandler = R8125ReturnNetBufferLists;
    Chars.CancelSendHandler = R8125CancelSend;
    Chars.DevicePnPEventNotifyHandler = R8125DevicePnPEventNotify;
    Chars.ShutdownHandlerEx = R8125ShutdownEx;

    return NdisMRegisterMiniportDriver(DriverObject, RegistryPath, NULL, &Chars, &R8125MiniportDriverHandle);
}
