/*
 * PROJECT:     LiberNT Realtek RTL8852BU/RTL8832BU Native 802.11 USB Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NDIS 6.20 Native 802.11 miniport entrypoints and USB lifecycle
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "rtw8852bu.h"

#define NDEBUG
#include <debug.h>

static NDIS_HANDLE RtwuMiniportDriverHandle = NULL;

static VOID NTAPI
RtwuSendNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ NDIS_PORT_NUMBER PortNumber,
    _In_ ULONG SendFlags)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;
    PNET_BUFFER_LIST Current = NetBufferLists;
    BOOLEAN DispatchLevel = NDIS_TEST_SEND_AT_DISPATCH_LEVEL(SendFlags);

    UNREFERENCED_PARAMETER(PortNumber);

    while (Current)
    {
        PNET_BUFFER_LIST Next = NET_BUFFER_LIST_NEXT_NBL(Current);
        NET_BUFFER_LIST_STATUS(Current) =
            (InterlockedCompareExchange(&Adapter->Paused, 0, 0) != 0) ? NDIS_STATUS_PAUSED : NDIS_STATUS_MEDIA_DISCONNECTED;
        Current = Next;
    }

    NdisMSendNetBufferListsComplete(Adapter->MiniportHandle, NetBufferLists,
                                    DispatchLevel ? NDIS_SEND_COMPLETE_FLAGS_DISPATCH_LEVEL : 0);
}

static VOID NTAPI
RtwuReturnNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ ULONG ReturnFlags)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(NetBufferLists);
    UNREFERENCED_PARAMETER(ReturnFlags);
}

static VOID NTAPI
RtwuCancelSend(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ PVOID CancelId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(CancelId);
}

static VOID NTAPI
RtwuCancelOidRequest(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ PVOID RequestId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(RequestId);
}

static NDIS_STATUS NTAPI
RtwuPause(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ PNDIS_MINIPORT_PAUSE_PARAMETERS Params)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;
    UNREFERENCED_PARAMETER(Params);
    InterlockedExchange(&Adapter->Paused, 1);
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS NTAPI
RtwuRestart(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ PNDIS_MINIPORT_RESTART_PARAMETERS Params)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;
    UNREFERENCED_PARAMETER(Params);
    InterlockedExchange(&Adapter->Paused, 0);
    return NDIS_STATUS_SUCCESS;
}

static VOID NTAPI
RtwuHaltEx(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ NDIS_HALT_ACTION HaltAction)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;
    UNREFERENCED_PARAMETER(HaltAction);
    InterlockedExchange(&Adapter->Halting, 1);
    InterlockedExchange(&Adapter->Paused, 1);
    RtwuUsbReleaseConfiguration(Adapter);
    NdisFreeSpinLock(&Adapter->Lock);
    NdisFreeMemory(Adapter, sizeof(*Adapter), 0);
}

static VOID NTAPI
RtwuShutdownEx(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ NDIS_SHUTDOWN_ACTION Action)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;
    UNREFERENCED_PARAMETER(Action);
    InterlockedExchange(&Adapter->Halting, 1);
}

static VOID NTAPI
RtwuDevicePnPEventNotify(_In_ NDIS_HANDLE MiniportAdapterContext, _In_ PNET_DEVICE_PNP_EVENT Event)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(Event);
}

static NDIS_STATUS NTAPI
RtwuInitializeEx(
    _In_ NDIS_HANDLE MiniportAdapterHandle,
    _In_ NDIS_HANDLE MiniportDriverContext,
    _In_ PNDIS_MINIPORT_INIT_PARAMETERS MiniportInitParameters)
{
    PRTWU_ADAPTER Adapter;
    NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES RegAttrs;
    NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES GenAttrs;
    NDIS_STATUS Status;
    ULONG i;

    UNREFERENCED_PARAMETER(MiniportDriverContext);
    UNREFERENCED_PARAMETER(MiniportInitParameters);

    Adapter = (PRTWU_ADAPTER)NdisAllocateMemoryWithTagPriority(
        MiniportAdapterHandle, sizeof(*Adapter), RTWU_TAG, NormalPoolPriority);
    if (!Adapter)
        return NDIS_STATUS_RESOURCES;

    RtlZeroMemory(Adapter, sizeof(*Adapter));
    Adapter->MiniportHandle = MiniportAdapterHandle;
    Adapter->RadioOn = TRUE;
    Adapter->CurrentChannel = 1;
    Adapter->OperationMode = DOT11_OPERATION_MODE_EXTENSIBLE_STATION;
    Adapter->CurrentPhyType = dot11_phy_type_he;
    Adapter->AuthAlgorithm = DOT11_AUTH_ALGO_RSNA_PSK;
    Adapter->UnicastCipher = DOT11_CIPHER_ALGO_CCMP;
    Adapter->MulticastCipher = DOT11_CIPHER_ALGO_CCMP;
    Adapter->DesiredBssType = dot11_BSS_type_infrastructure;
    NdisAllocateSpinLock(&Adapter->Lock);

    NdisMGetDeviceProperty(MiniportAdapterHandle,
                           &Adapter->PhysicalDeviceObject,
                           NULL,
                           &Adapter->LowerDeviceObject,
                           NULL,
                           NULL);

    RtlZeroMemory(&RegAttrs, sizeof(RegAttrs));
    RegAttrs.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES;
    RegAttrs.Header.Revision = NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    RegAttrs.Header.Size = NDIS_SIZEOF_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    RegAttrs.MiniportAdapterContext = Adapter;
    RegAttrs.AttributeFlags = NDIS_MINIPORT_ATTRIBUTES_HARDWARE_DEVICE |
                              NDIS_MINIPORT_ATTRIBUTES_SURPRISE_REMOVE_OK;
    RegAttrs.InterfaceType = NdisInterfacePNPBus;

    Status = NdisMSetMiniportAttributes(MiniportAdapterHandle, (PNDIS_MINIPORT_ADAPTER_ATTRIBUTES)&RegAttrs);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    if (!NT_SUCCESS(RtwuUsbSelectConfiguration(Adapter)))
    {
        Status = NDIS_STATUS_HARD_ERRORS;
        goto Fail;
    }

    for (i = 0; i < RTWU_ADDR_LEN; ++i)
        Adapter->PermanentAddress[i] = RtwuRead8(Adapter, RTWU_REG_MAC_ADDR0 + i);
    if ((Adapter->PermanentAddress[0] & 1) ||
        (Adapter->PermanentAddress[0] == 0xFF && Adapter->PermanentAddress[1] == 0xFF))
    {
        /* Fallback locally administered Realtek OUI when eFuse has not been loaded yet. */
        Adapter->PermanentAddress[0] = 0x02;
        Adapter->PermanentAddress[1] = 0xE0;
        Adapter->PermanentAddress[2] = 0x4C;
        Adapter->PermanentAddress[3] = 0x88;
        Adapter->PermanentAddress[4] = 0x52;
        Adapter->PermanentAddress[5] = 0xB0;
    }
    RtlCopyMemory(Adapter->CurrentAddress, Adapter->PermanentAddress, RTWU_ADDR_LEN);
    Adapter->HardwareReady = TRUE;

    RtlZeroMemory(&GenAttrs, sizeof(GenAttrs));
    GenAttrs.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES;
    GenAttrs.Header.Revision = NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES_REVISION_2;
    GenAttrs.Header.Size = NDIS_SIZEOF_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES_REVISION_2;
    GenAttrs.MediaType = NdisMediumNative802_11;
    GenAttrs.PhysicalMediumType = NdisPhysicalMediumNative802_11;
    GenAttrs.MtuSize = RTWU_MTU_SIZE;
    GenAttrs.MaxXmitLinkSpeed = 1201000000ULL;
    GenAttrs.MaxRcvLinkSpeed = 1201000000ULL;
    GenAttrs.XmitLinkSpeed = NDIS_LINK_SPEED_UNKNOWN;
    GenAttrs.RcvLinkSpeed = NDIS_LINK_SPEED_UNKNOWN;
    GenAttrs.MediaConnectState = MediaConnectStateDisconnected;
    GenAttrs.MediaDuplexState = MediaDuplexStateHalf;
    GenAttrs.LookaheadSize = RTWU_MAX_80211_FRAME;
    GenAttrs.MacOptions = NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA |
                          NDIS_MAC_OPTION_TRANSFERS_NOT_PEND |
                          NDIS_MAC_OPTION_NO_LOOPBACK;
    GenAttrs.SupportedPacketFilters = NDIS_PACKET_TYPE_DIRECTED | NDIS_PACKET_TYPE_MULTICAST |
                                      NDIS_PACKET_TYPE_ALL_MULTICAST | NDIS_PACKET_TYPE_BROADCAST |
                                      NDIS_PACKET_TYPE_802_11_DIRECTED_MGMT |
                                      NDIS_PACKET_TYPE_802_11_BROADCAST_MGMT |
                                      NDIS_PACKET_TYPE_802_11_DIRECTED_DATA |
                                      NDIS_PACKET_TYPE_802_11_BROADCAST_DATA |
                                      NDIS_PACKET_TYPE_802_11_MULTICAST_DATA;
    GenAttrs.MaxMulticastListSize = 32;
    GenAttrs.MacAddressLength = RTWU_ADDR_LEN;
    RtlCopyMemory(GenAttrs.PermanentMacAddress, Adapter->PermanentAddress, RTWU_ADDR_LEN);
    RtlCopyMemory(GenAttrs.CurrentMacAddress, Adapter->CurrentAddress, RTWU_ADDR_LEN);
    GenAttrs.AccessType = NET_IF_ACCESS_BROADCAST;
    GenAttrs.DirectionType = NET_IF_DIRECTION_SENDRECEIVE;
    GenAttrs.ConnectionType = NET_IF_CONNECTION_DEDICATED;
    GenAttrs.IfType = IF_TYPE_IEEE80211;
    GenAttrs.IfConnectorPresent = TRUE;
    GenAttrs.SupportedOidList = (PNDIS_OID)RtwuSupportedOids;
    GenAttrs.SupportedOidListLength = RtwuSupportedOidCount * sizeof(NDIS_OID);

    Status = NdisMSetMiniportAttributes(MiniportAdapterHandle, (PNDIS_MINIPORT_ADAPTER_ATTRIBUTES)&GenAttrs);
    if (Status != NDIS_STATUS_SUCCESS)
        goto Fail;

    return NDIS_STATUS_SUCCESS;

Fail:
    RtwuUsbReleaseConfiguration(Adapter);
    NdisFreeSpinLock(&Adapter->Lock);
    NdisFreeMemory(Adapter, sizeof(*Adapter), 0);
    return Status;
}

static VOID NTAPI
RtwuUnload(_In_ PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);
    if (RtwuMiniportDriverHandle)
    {
        NdisMDeregisterMiniportDriver(RtwuMiniportDriverHandle);
        RtwuMiniportDriverHandle = NULL;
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
    Chars.InitializeHandlerEx = RtwuInitializeEx;
    Chars.HaltHandlerEx = RtwuHaltEx;
    Chars.UnloadHandler = RtwuUnload;
    Chars.PauseHandler = RtwuPause;
    Chars.RestartHandler = RtwuRestart;
    Chars.OidRequestHandler = RtwuOidRequest;
    Chars.CancelOidRequestHandler = RtwuCancelOidRequest;
    Chars.SendNetBufferListsHandler = RtwuSendNetBufferLists;
    Chars.ReturnNetBufferListsHandler = RtwuReturnNetBufferLists;
    Chars.CancelSendHandler = RtwuCancelSend;
    Chars.DevicePnPEventNotifyHandler = RtwuDevicePnPEventNotify;
    Chars.ShutdownHandlerEx = RtwuShutdownEx;

    return NdisMRegisterMiniportDriver(DriverObject, RegistryPath, NULL, &Chars, &RtwuMiniportDriverHandle);
}
