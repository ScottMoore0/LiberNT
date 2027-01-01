/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WiFiCx Wi-Fi Direct, power offload, wake source, and capability deep-copy tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/network/wificx/wificx.cpp"
#include <hostrt.h>

#define TEST_DEVICE ((WDFDEVICE)&Dev)
#define TEST_ADAPTER ((NETADAPTER)&AdapterCtx)

extern "C" const WDFFUNC *WdfFunctions = NULL;
extern "C" PWDF_DRIVER_GLOBALS WdfDriverGlobals = NULL;
extern "C" BOOLEAN WdfClientVersionHigherThanFramework = FALSE;

static WX_DEVICE Dev;
static WX_ADAPTER AdapterCtx;
static WX_DIRECT_DEVICE DirectCtx;
static ULONG DirectCreated, DirectDeleted;

static PVOID NTAPI TestGetTypedContext(PWDF_DRIVER_GLOBALS Globals, WDFOBJECT Handle, PCWDF_OBJECT_CONTEXT_TYPE_INFO TypeInfo)
{
    if (Handle == (WDFOBJECT)TEST_DEVICE)
        return (PVOID)&Dev;
    if (Handle == (WDFOBJECT)TEST_ADAPTER)
        return (PVOID)&AdapterCtx;
    if (Handle == (WDFOBJECT)&DirectCtx)
        return (PVOID)&DirectCtx;
    return NULL;
}

static NTSTATUS NTAPI TestObjectCreate(PWDF_DRIVER_GLOBALS Globals, PWDF_OBJECT_ATTRIBUTES Attributes, WDFOBJECT *Object)
{
    RtlZeroMemory(&DirectCtx, sizeof(DirectCtx));
    DirectCreated++;
    *Object = (WDFOBJECT)&DirectCtx;
    return STATUS_SUCCESS;
}

static VOID NTAPI TestObjectDelete(PWDF_DRIVER_GLOBALS Globals, WDFOBJECT Object)
{
    DirectDeleted++;
}

extern "C" NTSTATUS NTAPI NdisConvertNdisStatusToNtStatus(NDIS_STATUS Status)
{
    return (NTSTATUS)Status;
}

int main()
{
    static WDFFUNC Functions[WdfFunctionTableNumEntries];
    Functions[WdfObjectGetTypedContextWorkerTableIndex] = (WDFFUNC)TestGetTypedContext;
    Functions[WdfObjectCreateTableIndex] = (WDFFUNC)TestObjectCreate;
    Functions[WdfObjectDeleteTableIndex] = (WDFFUNC)TestObjectDelete;
    WdfFunctions = Functions;

    RtlZeroMemory(&Dev, sizeof(Dev));
    Dev.Device = TEST_DEVICE;
    InitializeListHead(&Dev.Tasks);
    InitializeListHead(&Dev.PowerOffloads);
    InitializeListHead(&Dev.WakeSources);
    KeInitializeSpinLock(&Dev.TaskLock);
    ExInitializeRundownProtection(&Dev.EngineRundown);
    ExWaitForRundownProtectionRelease(&Dev.EngineRundown);

    /* 1. Deep-copy Wi-Fi Direct capabilities */
    DOT11_AUTH_CIPHER_PAIR Unicast[1] = { { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP } };
    DOT11_AUTH_CIPHER_PAIR Multicast[1] = { { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP } };
    WDI_MAC_ADDRESS Mac = { { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 } };
    WIFI_WIFIDIRECT_CAPABILITIES WfdCaps;
    RtlZeroMemory(&WfdCaps, sizeof(WfdCaps)); WfdCaps.Size = sizeof(WfdCaps);
    WfdCaps.WFDRoleCount = 2;
    WfdCaps.NumSupportedUnicastAlgorithms = 1;
    WfdCaps.UnicastAlgorithms = Unicast;
    WfdCaps.NumSupportedMulticastDataAlgorithms = 1;
    WfdCaps.MulticastDataAlgorithms = Multicast;
    WfdCaps.NumInterfaceAddresses = 1;
    WfdCaps.InterfaceAddressList = &Mac;
    HOST_CHECK(WxDeviceSetWiFiDirectCapabilities(NULL, TEST_DEVICE, &WfdCaps) == STATUS_SUCCESS);
    HOST_CHECK(Dev.WifiDirectCapabilities.UnicastAlgorithms != Unicast);
    HOST_CHECK(Dev.WifiDirectCapabilities.UnicastAlgorithms[0].CipherAlgoId == DOT11_CIPHER_ALGO_CCMP);
    HOST_CHECK(Dev.WifiDirectCapabilities.InterfaceAddressList != &Mac);
    HOST_CHECK(Dev.WifiDirectCapabilities.InterfaceAddressList[0].Address[5] == 0x55);

    /* 2. Wi-Fi Direct device creation, initialization, and unique port ID */
    WIFIDIRECT_DEVICE_INIT_INTERNAL Init = { TEST_DEVICE, 0 };
    WIFIDIRECTDEVICE DirectObj = NULL;
    HOST_CHECK(WxDirectDeviceCreate(NULL, (WIFIDIRECT_DEVICE_INIT *)&Init, NULL, &DirectObj) == STATUS_SUCCESS);
    HOST_CHECK(DirectObj != NULL && DirectCreated == 1);
    HOST_CHECK(WxDirectDeviceGetPortId(NULL, DirectObj) == 1);
    HOST_CHECK(WxDirectDeviceInitialize(NULL, DirectObj) == STATUS_SUCCESS);
    HOST_CHECK(DirectCtx.Initialized);

    /* 3. Power offload capabilities and list enumeration */
    WIFI_ADAPTER_POWER_OFFLOAD_RSN_REKEY_CAPABILITIES RsnCaps;
    RtlZeroMemory(&RsnCaps, sizeof(RsnCaps)); RsnCaps.Size = sizeof(RsnCaps); RsnCaps.Enabled = TRUE;
    WxAdapterPowerOffloadSetRsnRekeyCapabilities(NULL, TEST_ADAPTER, &RsnCaps);
    HOST_CHECK(AdapterCtx.RsnRekeyCapabilities.Enabled == TRUE);

    WX_POWER_OFFLOAD *RsnOffload = (WX_POWER_OFFLOAD *)ExAllocatePoolZero(NonPagedPoolNx, sizeof(WX_POWER_OFFLOAD), WX_TAG);
    RsnOffload->Adapter = TEST_ADAPTER;
    RsnOffload->Type = WifiPowerOffloadType80211RsnRekey;
    RtlZeroMemory(&RsnOffload->Params.RsnRekey, sizeof(RsnOffload->Params.RsnRekey)); RsnOffload->Params.RsnRekey.Size = sizeof(RsnOffload->Params.RsnRekey);
    RsnOffload->Params.RsnRekey.ProtocolOffloadId = 7;
    RsnOffload->Params.RsnRekey.ReplayCounter = 42;
    RsnOffload->Params.RsnRekey.KCKLength = 16;
    InsertTailList(&Dev.PowerOffloads, &RsnOffload->Link);
    Dev.PowerOffloadCount++;

    WX_POWER_OFFLOAD *ActOffload = (WX_POWER_OFFLOAD *)ExAllocatePoolZero(NonPagedPoolNx, sizeof(WX_POWER_OFFLOAD), WX_TAG);
    ActOffload->Adapter = TEST_ADAPTER;
    ActOffload->Type = WifiPowerOffloadTypeWakeOnIncomingActionFrame;
    RtlZeroMemory(&ActOffload->Params.ActionFrame, sizeof(ActOffload->Params.ActionFrame)); ActOffload->Params.ActionFrame.Size = sizeof(ActOffload->Params.ActionFrame);
    ActOffload->Params.ActionFrame.FilterOnFrameAction = TRUE;
    ActOffload->Params.ActionFrame.ActionFrameCategory = 4;
    ActOffload->Params.ActionFrame.ActionFrameAction = 9;
    InsertTailList(&Dev.PowerOffloads, &ActOffload->Link);
    Dev.PowerOffloadCount++;

    WIFI_POWER_OFFLOAD_LIST OffloadList;
    RtlZeroMemory(&OffloadList, sizeof(OffloadList)); OffloadList.Size = sizeof(OffloadList);
    WxDeviceGetPowerOffloadList(NULL, TEST_DEVICE, &OffloadList);
    HOST_CHECK(WxPowerOffloadListGetCount(NULL, &OffloadList) == 2);
    WIFIPOWEROFFLOAD Elem0 = WxPowerOffloadListGetElement(NULL, &OffloadList, 0);
    WIFIPOWEROFFLOAD Elem1 = WxPowerOffloadListGetElement(NULL, &OffloadList, 1);
    HOST_CHECK(WxPowerOffloadGetType(NULL, Elem0) == WifiPowerOffloadType80211RsnRekey);
    HOST_CHECK(WxPowerOffloadGetAdapter(NULL, Elem0) == TEST_ADAPTER);
    WIFI_POWER_OFFLOAD_80211RSNREKEY_PARAMETERS RsnOut;
    RtlZeroMemory(&RsnOut, sizeof(RsnOut)); RsnOut.Size = sizeof(RsnOut);
    WxPowerOffloadGet80211RSNRekeyParameters(NULL, Elem0, &RsnOut);
    HOST_CHECK(RsnOut.ProtocolOffloadId == 7 && RsnOut.ReplayCounter == 42 && RsnOut.KCKLength == 16);

    WIFI_POWER_OFFLOAD_ACTION_FRAME_WAKE_PATTERN_PARAMETERS ActOut;
    RtlZeroMemory(&ActOut, sizeof(ActOut)); ActOut.Size = sizeof(ActOut);
    WxPowerOffloadGetActionFrameWakePatternParameters(NULL, Elem1, &ActOut);
    HOST_CHECK(ActOut.FilterOnFrameAction && ActOut.ActionFrameCategory == 4 && ActOut.ActionFrameAction == 9);
    HOST_CHECK(WxPowerOffloadListGetElement(NULL, &OffloadList, 2) == NULL);

    /* 4. Wake capabilities, wake reason, and wake source enumeration */
    WIFI_ADAPTER_WAKE_CAPABILITIES WakeCaps;
    RtlZeroMemory(&WakeCaps, sizeof(WakeCaps)); WakeCaps.Size = sizeof(WakeCaps);
    WakeCaps.NloDiscovery = TRUE;
    WakeCaps.FourWayHandshakeRequest = TRUE;
    WxAdapterSetWakeCapabilities(NULL, TEST_ADAPTER, &WakeCaps);
    HOST_CHECK(AdapterCtx.WakeCapabilities.NloDiscovery && AdapterCtx.WakeCapabilities.FourWayHandshakeRequest);
    WxAdapterReportWakeReason(NULL, TEST_ADAPTER, WifiWakeReasonTypeIncomingActionFrame);
    HOST_CHECK(AdapterCtx.LastWakeReason == WifiWakeReasonTypeIncomingActionFrame);

    WX_WAKE_SOURCE *WakeSrc = (WX_WAKE_SOURCE *)ExAllocatePoolZero(NonPagedPoolNx, sizeof(WX_WAKE_SOURCE), WX_TAG);
    WakeSrc->Adapter = TEST_ADAPTER;
    WakeSrc->Type = WifiWakeSourceTypeNloDiscovery;
    InsertTailList(&Dev.WakeSources, &WakeSrc->Link);
    Dev.WakeSourceCount++;

    WIFI_WAKE_SOURCE_LIST WakeList;
    RtlZeroMemory(&WakeList, sizeof(WakeList)); WakeList.Size = sizeof(WakeList);
    WxDeviceGetWakeSourceList(NULL, TEST_DEVICE, &WakeList);
    HOST_CHECK(WxWakeSourceListGetCount(NULL, &WakeList) == 1);
    WIFIWAKESOURCE WakeElem = WxWakeSourceListGetElement(NULL, &WakeList, 0);
    HOST_CHECK(WxWakeSourceGetType(NULL, WakeElem) == WifiWakeSourceTypeNloDiscovery);
    HOST_CHECK(WxWakeSourceGetAdapter(NULL, WakeElem) == TEST_ADAPTER);
    HOST_CHECK(WxWakeSourceListGetElement(NULL, &WakeList, 1) == NULL);

    /* 5. Cleanup frees deep-copied arrays and lists cleanly */
    WxDeviceCleanup((WDFOBJECT)TEST_DEVICE);
    HOST_CHECK(Dev.WifiDirectUnicastCopy == NULL && Dev.PowerOffloadCount == 0 && Dev.WakeSourceCount == 0);

    return HOST_CHECK_DONE();
}
