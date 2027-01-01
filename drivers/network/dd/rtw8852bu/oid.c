/*
 * PROJECT:     LiberNT Realtek RTL8852BU/RTL8832BU Native 802.11 USB Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NDIS 6.20 and Native 802.11 Wi-Fi 6 OID handling
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "rtw8852bu.h"

const NDIS_OID RtwuSupportedOids[] =
{
    OID_GEN_SUPPORTED_LIST,
    OID_GEN_HARDWARE_STATUS,
    OID_GEN_MEDIA_SUPPORTED,
    OID_GEN_MEDIA_IN_USE,
    OID_GEN_PHYSICAL_MEDIUM,
    OID_GEN_MAXIMUM_FRAME_SIZE,
    OID_GEN_MAXIMUM_TOTAL_SIZE,
    OID_GEN_TRANSMIT_BLOCK_SIZE,
    OID_GEN_RECEIVE_BLOCK_SIZE,
    OID_GEN_TRANSMIT_BUFFER_SPACE,
    OID_GEN_RECEIVE_BUFFER_SPACE,
    OID_GEN_VENDOR_ID,
    OID_GEN_VENDOR_DESCRIPTION,
    OID_GEN_VENDOR_DRIVER_VERSION,
    OID_GEN_DRIVER_VERSION,
    OID_GEN_CURRENT_PACKET_FILTER,
    OID_GEN_CURRENT_LOOKAHEAD,
    OID_GEN_MAXIMUM_LOOKAHEAD,
    OID_GEN_LINK_SPEED,
    OID_GEN_MEDIA_CONNECT_STATUS,
    OID_GEN_MAXIMUM_SEND_PACKETS,
    OID_GEN_MAC_OPTIONS,
    OID_GEN_XMIT_OK,
    OID_GEN_RCV_OK,
    OID_GEN_XMIT_ERROR,
    OID_GEN_RCV_ERROR,
    OID_GEN_RCV_NO_BUFFER,
    OID_GEN_STATISTICS,
    OID_DOT11_MPDU_MAX_LENGTH,
    OID_DOT11_OPERATION_MODE_CAPABILITY,
    OID_DOT11_CURRENT_OPERATION_MODE,
    OID_DOT11_CURRENT_PACKET_FILTER,
    OID_DOT11_CURRENT_PHY_TYPE,
    OID_DOT11_SUPPORTED_PHY_TYPES,
    OID_DOT11_EXTSTA_CAPABILITY,
    OID_DOT11_NIC_POWER_STATE,
    OID_DOT11_HARDWARE_PHY_STATE,
    OID_DOT11_MAC_ADDRESS,
    OID_DOT11_PERMANENT_ADDRESS,
    OID_DOT11_CURRENT_ADDRESS,
    OID_DOT11_CURRENT_CHANNEL_NUMBER,
    OID_DOT11_DESIRED_BSS_TYPE,
    OID_DOT11_ENABLED_AUTHENTICATION_ALGORITHM,
    OID_DOT11_ENABLED_UNICAST_CIPHER_ALGORITHM,
    OID_DOT11_ENABLED_MULTICAST_CIPHER_ALGORITHM,
};

const ULONG RtwuSupportedOidCount = RTL_NUMBER_OF(RtwuSupportedOids);

static NDIS_STATUS
RtwuQueryBuffer(
    _Inout_ PNDIS_OID_REQUEST Request,
    _In_reads_bytes_(Length) const VOID *Data,
    _In_ ULONG Length)
{
    if (Request->DATA.QUERY_INFORMATION.InformationBufferLength < Length)
    {
        Request->DATA.QUERY_INFORMATION.BytesNeeded = Length;
        return NDIS_STATUS_BUFFER_TOO_SHORT;
    }
    if (Length > 0)
        RtlCopyMemory(Request->DATA.QUERY_INFORMATION.InformationBuffer, Data, Length);
    Request->DATA.QUERY_INFORMATION.BytesWritten = Length;
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS
RtwuQueryUlong(
    _Inout_ PNDIS_OID_REQUEST Request,
    _In_ ULONG Value)
{
    return RtwuQueryBuffer(Request, &Value, sizeof(Value));
}

NDIS_STATUS NTAPI
RtwuOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _Inout_ PNDIS_OID_REQUEST Request)
{
    PRTWU_ADAPTER Adapter = (PRTWU_ADAPTER)MiniportAdapterContext;

    if (Request->RequestType == NdisRequestQueryInformation ||
        Request->RequestType == NdisRequestQueryStatistics)
    {
        static const CHAR Desc[] = "Realtek 8832BU/8852BU Wireless LAN WiFi 6 USB Adapter";
        switch (Request->DATA.QUERY_INFORMATION.Oid)
        {
            case OID_GEN_SUPPORTED_LIST:
                return RtwuQueryBuffer(Request, RtwuSupportedOids, RtwuSupportedOidCount * sizeof(NDIS_OID));
            case OID_GEN_HARDWARE_STATUS:
                return RtwuQueryUlong(Request, Adapter->HardwareReady ? NdisHardwareStatusReady : NdisHardwareStatusInitializing);
            case OID_GEN_MEDIA_SUPPORTED:
            case OID_GEN_MEDIA_IN_USE:
                return RtwuQueryUlong(Request, NdisMediumNative802_11);
            case OID_GEN_PHYSICAL_MEDIUM:
                return RtwuQueryUlong(Request, NdisPhysicalMediumNative802_11);
            case OID_GEN_MAXIMUM_FRAME_SIZE:
                return RtwuQueryUlong(Request, RTWU_MTU_SIZE);
            case OID_GEN_MAXIMUM_TOTAL_SIZE:
            case OID_GEN_TRANSMIT_BLOCK_SIZE:
            case OID_GEN_RECEIVE_BLOCK_SIZE:
            case OID_GEN_CURRENT_LOOKAHEAD:
            case OID_GEN_MAXIMUM_LOOKAHEAD:
                return RtwuQueryUlong(Request, RTWU_MAX_80211_FRAME);
            case OID_GEN_TRANSMIT_BUFFER_SPACE:
                return RtwuQueryUlong(Request, RTWU_MAX_80211_FRAME * RTWU_TX_QUEUE_DEPTH);
            case OID_GEN_RECEIVE_BUFFER_SPACE:
                return RtwuQueryUlong(Request, RTWU_RX_BUFFER_SIZE);
            case OID_GEN_VENDOR_ID:
                return RtwuQueryUlong(Request, ((ULONG)Adapter->PermanentAddress[0] << 16) |
                                               ((ULONG)Adapter->PermanentAddress[1] << 8) |
                                               Adapter->PermanentAddress[2]);
            case OID_GEN_VENDOR_DESCRIPTION:
                return RtwuQueryBuffer(Request, Desc, sizeof(Desc));
            case OID_GEN_VENDOR_DRIVER_VERSION:
                return RtwuQueryUlong(Request, 0x00010000UL);
            case OID_GEN_DRIVER_VERSION:
            {
                USHORT Ver = (6 << 8) | 20;
                return RtwuQueryBuffer(Request, &Ver, sizeof(Ver));
            }
            case OID_GEN_CURRENT_PACKET_FILTER:
                return RtwuQueryUlong(Request, Adapter->PacketFilter);
            case OID_GEN_LINK_SPEED:
                return RtwuQueryUlong(Request, Adapter->Connected ? 12000000UL : 0);
            case OID_GEN_MEDIA_CONNECT_STATUS:
                return RtwuQueryUlong(Request, Adapter->Connected ? NdisMediaStateConnected : NdisMediaStateDisconnected);
            case OID_GEN_MAXIMUM_SEND_PACKETS:
                return RtwuQueryUlong(Request, RTWU_TX_QUEUE_DEPTH);
            case OID_GEN_MAC_OPTIONS:
                return RtwuQueryUlong(Request, NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA |
                                               NDIS_MAC_OPTION_TRANSFERS_NOT_PEND |
                                               NDIS_MAC_OPTION_NO_LOOPBACK);
            case OID_GEN_XMIT_OK:
                return RtwuQueryUlong(Request, (ULONG)Adapter->TxOk);
            case OID_GEN_RCV_OK:
                return RtwuQueryUlong(Request, (ULONG)Adapter->RxOk);
            case OID_GEN_XMIT_ERROR:
                return RtwuQueryUlong(Request, (ULONG)Adapter->TxError);
            case OID_GEN_RCV_ERROR:
                return RtwuQueryUlong(Request, (ULONG)Adapter->RxError);
            case OID_GEN_RCV_NO_BUFFER:
                return RtwuQueryUlong(Request, 0);
            case OID_GEN_STATISTICS:
            {
                NDIS_STATISTICS_INFO Stats;
                RtlZeroMemory(&Stats, sizeof(Stats));
                Stats.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
                Stats.Header.Revision = NDIS_STATISTICS_INFO_REVISION_1;
                Stats.Header.Size = sizeof(Stats);
                Stats.SupportedStatistics = NDIS_STATISTICS_FLAGS_VALID_BYTES_RCV |
                                            NDIS_STATISTICS_FLAGS_VALID_BYTES_XMIT |
                                            NDIS_STATISTICS_FLAGS_VALID_RCV_ERROR |
                                            NDIS_STATISTICS_FLAGS_VALID_XMIT_ERROR |
                                            NDIS_STATISTICS_FLAGS_VALID_DIRECTED_FRAMES_RCV |
                                            NDIS_STATISTICS_FLAGS_VALID_DIRECTED_FRAMES_XMIT;
                Stats.ifHCInOctets = Adapter->RxBytes;
                Stats.ifHCInUcastPkts = Adapter->RxOk;
                Stats.ifInErrors = Adapter->RxError;
                Stats.ifHCOutOctets = Adapter->TxBytes;
                Stats.ifHCOutUcastPkts = Adapter->TxOk;
                Stats.ifOutErrors = Adapter->TxError;
                return RtwuQueryBuffer(Request, &Stats, sizeof(Stats));
            }
            case OID_DOT11_MPDU_MAX_LENGTH:
                return RtwuQueryUlong(Request, RTWU_MAX_80211_FRAME);
            case OID_DOT11_OPERATION_MODE_CAPABILITY:
            {
                DOT11_OPERATION_MODE_CAPABILITY Cap;
                RtlZeroMemory(&Cap, sizeof(Cap));
                Cap.uMajorVersion = 2;
                Cap.uMinorVersion = 0;
                Cap.uNumOfTXBuffers = RTWU_TX_QUEUE_DEPTH;
                Cap.uNumOfRXBuffers = 8;
                Cap.uOpModeCapability = DOT11_OPERATION_MODE_EXTENSIBLE_STATION;
                return RtwuQueryBuffer(Request, &Cap, sizeof(Cap));
            }
            case OID_DOT11_CURRENT_OPERATION_MODE:
            {
                DOT11_CURRENT_OPERATION_MODE Mode;
                RtlZeroMemory(&Mode, sizeof(Mode));
                Mode.uCurrentOpMode = Adapter->OperationMode;
                return RtwuQueryBuffer(Request, &Mode, sizeof(Mode));
            }
            case OID_DOT11_CURRENT_PACKET_FILTER:
                return RtwuQueryUlong(Request, Adapter->PacketFilter);
            case OID_DOT11_CURRENT_PHY_TYPE:
                return RtwuQueryUlong(Request, (ULONG)Adapter->CurrentPhyType);
            case OID_DOT11_SUPPORTED_PHY_TYPES:
            {
                struct
                {
                    ULONG uNumOfEntries;
                    ULONG uTotalNumOfEntries;
                    DOT11_PHY_TYPE dot11PHYType[5];
                } Phys;
                Phys.uNumOfEntries = 5;
                Phys.uTotalNumOfEntries = 5;
                Phys.dot11PHYType[0] = dot11_phy_type_erp;
                Phys.dot11PHYType[1] = dot11_phy_type_ofdm;
                Phys.dot11PHYType[2] = dot11_phy_type_ht;
                Phys.dot11PHYType[3] = dot11_phy_type_vht;
                Phys.dot11PHYType[4] = dot11_phy_type_he;
                return RtwuQueryBuffer(Request, &Phys, sizeof(Phys));
            }
            case OID_DOT11_EXTSTA_CAPABILITY:
            {
                DOT11_EXTSTA_CAPABILITY Cap;
                RtlZeroMemory(&Cap, sizeof(Cap));
                Cap.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
                Cap.Header.Revision = DOT11_EXTSTA_CAPABILITY_REVISION_1;
                Cap.Header.Size = sizeof(Cap);
                Cap.uScanSSIDListSize = 1;
                Cap.uDesiredBSSIDListSize = 1;
                Cap.uDesiredSSIDListSize = 1;
                Cap.uPrivacyExemptionListSize = 4;
                Cap.uKeyMappingTableSize = 4;
                Cap.uDefaultKeyTableSize = DOT11_MAX_NUM_DEFAULT_KEY;
                return RtwuQueryBuffer(Request, &Cap, sizeof(Cap));
            }
            case OID_DOT11_NIC_POWER_STATE:
            case OID_DOT11_HARDWARE_PHY_STATE:
            {
                BOOLEAN On = Adapter->RadioOn;
                return RtwuQueryBuffer(Request, &On, sizeof(On));
            }
            case OID_DOT11_MAC_ADDRESS:
            case OID_DOT11_CURRENT_ADDRESS:
                return RtwuQueryBuffer(Request, Adapter->CurrentAddress, RTWU_ADDR_LEN);
            case OID_DOT11_PERMANENT_ADDRESS:
                return RtwuQueryBuffer(Request, Adapter->PermanentAddress, RTWU_ADDR_LEN);
            case OID_DOT11_CURRENT_CHANNEL_NUMBER:
                return RtwuQueryUlong(Request, Adapter->CurrentChannel);
            case OID_DOT11_DESIRED_BSS_TYPE:
                return RtwuQueryUlong(Request, (ULONG)Adapter->DesiredBssType);
            case OID_DOT11_ENABLED_AUTHENTICATION_ALGORITHM:
                return RtwuQueryUlong(Request, (ULONG)Adapter->AuthAlgorithm);
            case OID_DOT11_ENABLED_UNICAST_CIPHER_ALGORITHM:
                return RtwuQueryUlong(Request, (ULONG)Adapter->UnicastCipher);
            case OID_DOT11_ENABLED_MULTICAST_CIPHER_ALGORITHM:
                return RtwuQueryUlong(Request, (ULONG)Adapter->MulticastCipher);
            default:
                return NDIS_STATUS_NOT_SUPPORTED;
        }
    }

    if (Request->RequestType == NdisRequestSetInformation)
    {
        ULONG Len = Request->DATA.SET_INFORMATION.InformationBufferLength;
        PVOID Buf = Request->DATA.SET_INFORMATION.InformationBuffer;

        switch (Request->DATA.SET_INFORMATION.Oid)
        {
            case OID_GEN_CURRENT_PACKET_FILTER:
            case OID_DOT11_CURRENT_PACKET_FILTER:
                if (Len < sizeof(ULONG))
                    return NDIS_STATUS_INVALID_LENGTH;
                Adapter->PacketFilter = *(PULONG)Buf;
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
                return NDIS_STATUS_SUCCESS;
            case OID_GEN_CURRENT_LOOKAHEAD:
                if (Len < sizeof(ULONG))
                    return NDIS_STATUS_INVALID_LENGTH;
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
                return NDIS_STATUS_SUCCESS;
            case OID_DOT11_CURRENT_OPERATION_MODE:
                if (Len < sizeof(DOT11_CURRENT_OPERATION_MODE))
                    return NDIS_STATUS_INVALID_LENGTH;
                Adapter->OperationMode = ((PDOT11_CURRENT_OPERATION_MODE)Buf)->uCurrentOpMode;
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(DOT11_CURRENT_OPERATION_MODE);
                return NDIS_STATUS_SUCCESS;
            case OID_DOT11_NIC_POWER_STATE:
                if (Len < sizeof(BOOLEAN))
                    return NDIS_STATUS_INVALID_LENGTH;
                Adapter->RadioOn = *(PBOOLEAN)Buf != FALSE;
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(BOOLEAN);
                return NDIS_STATUS_SUCCESS;
            case OID_DOT11_CURRENT_CHANNEL_NUMBER:
                if (Len < sizeof(ULONG))
                    return NDIS_STATUS_INVALID_LENGTH;
                Adapter->CurrentChannel = *(PULONG)Buf;
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
                return NDIS_STATUS_SUCCESS;
            case OID_DOT11_DESIRED_BSS_TYPE:
                if (Len < sizeof(ULONG))
                    return NDIS_STATUS_INVALID_LENGTH;
                Adapter->DesiredBssType = (DOT11_BSS_TYPE)(*(PULONG)Buf);
                Request->DATA.SET_INFORMATION.BytesRead = sizeof(ULONG);
                return NDIS_STATUS_SUCCESS;
            default:
                return NDIS_STATUS_NOT_SUPPORTED;
        }
    }

    return NDIS_STATUS_NOT_SUPPORTED;
}
