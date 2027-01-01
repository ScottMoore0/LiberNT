/*
 * PROJECT:     LiberNT WiFiCx
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Wi-Fi WDF class extension: client binding, device bring-up and WDI command transport
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif193.001@gmail.com>
 */

#include <ntddk.h>
#include <wdf.h>
#include <netadaptercx.h>
#include <wificx.h>
#include <wificxpoweroffload.h>
#include <wificxpoweroffloadlist.h>
#include <wificxwakesource.h>
#include <wificxwakesourcelist.h>
#include <wdfcx.h>
#include <wdfldr.h>
#include <netadapter_p.h>

extern "C"
NTSTATUS
NTAPI
NdisConvertNdisStatusToNtStatus(
    _In_ NDIS_STATUS Status);

typedef WDFOBJECT (NTAPI *PFN_NETADAPTERGETPARENT)(PNET_DRIVER_GLOBALS, NETADAPTER);
typedef NTSTATUS (NTAPI *PFN_NETADAPTERINITALLOCATECONTEXT)(PNET_DRIVER_GLOBALS, NETADAPTER_INIT *, WDF_OBJECT_ATTRIBUTES *, void **);
typedef void * (NTAPI *PFN_NETADAPTERINITGETTYPEDCONTEXTWORKER)(PNET_DRIVER_GLOBALS, NETADAPTER_INIT *, CONST WDF_OBJECT_CONTEXT_TYPE_INFO *);
typedef NTSTATUS (NTAPI *PFN_NETDRIVEREXTENSIONINITIALIZE)(PNET_DRIVER_GLOBALS, WDFDRIVER, const NET_DRIVER_EXTENSION_CONFIG *);
typedef NETADAPTEREXT_INIT * (NTAPI *PFN_NETADAPTEREXTENSIONINITALLOCATE)(PNET_DRIVER_GLOBALS, NETADAPTER_INIT *);
typedef void (NTAPI *PFN_NETADAPTEREXTENSIONINITSETOIDREQUESTPREPROCESSCALLBACK)(PNET_DRIVER_GLOBALS, NETADAPTEREXT_INIT *, PFN_NET_ADAPTER_PRE_PROCESS_OID_REQUEST);
typedef void (NTAPI *PFN_NETADAPTERDISPATCHPREPROCESSEDOIDREQUEST)(PNET_DRIVER_GLOBALS, NETADAPTER, NDIS_OID_REQUEST *, WDFCONTEXT);
typedef void (NTAPI *PFN_NETADAPTERCOMPLETEOIDREQUEST)(PNET_DRIVER_GLOBALS, NETADAPTER, NDIS_OID_REQUEST *, NDIS_STATUS);
typedef NDIS_HANDLE (NTAPI *PFN_NETADAPTERWDMGETNDISHANDLE)(PNET_DRIVER_GLOBALS, NETADAPTER);
typedef UINT8 (NTAPI *PFN_NETTXQUEUEGETDEMUXWMMINFO)(PNET_DRIVER_GLOBALS, NETPACKETQUEUE);
typedef void (NTAPI *PFN_NETTXQUEUEGETDEMUXPEERADDRESSV2)(PNET_DRIVER_GLOBALS, NETPACKETQUEUE, NET_EUI48_ADDRESS *);
typedef void (NTAPI *PFN_NETADAPTERWIFIPEER)(PNET_DRIVER_GLOBALS, NETADAPTER, const NET_EUI48_ADDRESS *);

#define WX_TAG 'xCiW'
#define WX_COMMAND_TIMEOUT_MS 5000
#define WX_TASK_TIMEOUT_MS 30000
#define WX_RESPONSE_BUFFER_SIZE 4096
#define WX_DEFAULT_PORT_ID 0

typedef struct _WX_TASK
{
    LIST_ENTRY Link;
    UINT32 TransactionId;
    UINT16 CompletionId;
    NDIS_STATUS Status;
    KEVENT Done;
} WX_TASK;

typedef struct _WX_TLV
{
    PUCHAR Buffer;
    ULONG Length;
    ULONG Capacity;
    BOOLEAN Failed;
} WX_TLV;

#define WX_MAX_POWER_OFFLOADS 16
#define WX_MAX_WAKE_SOURCES   16

typedef struct _WX_POWER_OFFLOAD
{
    LIST_ENTRY Link;
    NETADAPTER Adapter;
    WIFI_POWER_OFFLOAD_TYPE Type;
    union
    {
        WIFI_POWER_OFFLOAD_80211RSNREKEY_PARAMETERS RsnRekey;
        WIFI_POWER_OFFLOAD_ACTION_FRAME_WAKE_PATTERN_PARAMETERS ActionFrame;
    } Params;
} WX_POWER_OFFLOAD;

typedef struct _WX_WAKE_SOURCE
{
    LIST_ENTRY Link;
    NETADAPTER Adapter;
    WIFI_WAKE_SOURCE_TYPE Type;
} WX_WAKE_SOURCE;

typedef struct _WIFIDIRECT_DEVICE_INIT
{
    WDFDEVICE ParentDevice;
    ULONG PortId;
} WIFIDIRECT_DEVICE_INIT_INTERNAL;

typedef struct _WX_DIRECT_DEVICE
{
    WDFDEVICE ParentDevice;
    ULONG PortId;
    BOOLEAN Initialized;
} WX_DIRECT_DEVICE;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(WX_DIRECT_DEVICE, WxGetDirectDevice);

typedef struct _WX_DEVICE
{
    WDFDEVICE Device;
    WIFI_DEVICE_CONFIG Config;
    WIFI_DEVICE_CAPABILITIES DeviceCapabilities;
    WIFI_WIFIDIRECT_CAPABILITIES WifiDirectCapabilities;
    PDOT11_AUTH_CIPHER_PAIR WifiDirectUnicastCopy;
    PDOT11_AUTH_CIPHER_PAIR WifiDirectMulticastCopy;
    WDI_MAC_ADDRESS *WifiDirectInterfaceAddressesCopy;
    WX_TLV StationTlv;
    WX_TLV BandTlv;
    WX_TLV PhyTlv;
    FAST_MUTEX EngineMutex;
    EX_RUNDOWN_REF EngineRundown;
    PVOID volatile Engine;
    BOOLEAN EngineFailed;
    NETADAPTER_INIT *CreatingAdapterInit;
    WIFI_ADAPTER_TYPE CreatingAdapterType;
    NETADAPTER StationAdapter;
    volatile LONG NextPortId;
    volatile LONG NextTransactionId;
    KSPIN_LOCK TaskLock;
    LIST_ENTRY Tasks;
    LIST_ENTRY PowerOffloads;
    ULONG PowerOffloadCount;
    LIST_ENTRY WakeSources;
    ULONG WakeSourceCount;
} WX_DEVICE;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(WX_DEVICE, WxGetDevice);

typedef struct _WX_ADAPTER
{
    WDFDEVICE Device;
    ULONG PortId;
    WIFI_ADAPTER_TYPE Type;
    WIFI_ADAPTER_POWER_OFFLOAD_RSN_REKEY_CAPABILITIES RsnRekeyCapabilities;
    WIFI_ADAPTER_WAKE_CAPABILITIES WakeCapabilities;
    WIFI_WAKE_REASON_TYPE LastWakeReason;
} WX_ADAPTER;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(WX_ADAPTER, WxGetAdapter);

typedef struct _WX_ADAPTER_INIT
{
    WIFI_ADAPTER_TYPE Type;
} WX_ADAPTER_INIT;

WDF_DECLARE_CONTEXT_TYPE(WX_ADAPTER_INIT);

typedef struct _WX_REQUEST
{
    PUCHAR Buffer;
    UINT InputLength;
    UINT OutputLength;
    UINT16 MessageId;
    UINT BytesNeeded;
    NTSTATUS Status;
    UINT BytesWritten;
    volatile LONG Completed;
    volatile LONG TimedOut;
    PNDIS_OID_REQUEST EngineCommand;
    struct _WX_DEVICE *Dev;
    KEVENT Done;
} WX_REQUEST;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(WX_REQUEST, WxGetRequest);

static EVT_WDFCX_DEVICE_POST_D0_ENTRY_POST_HARDWARE_ENABLED WxEvtPostD0EntryPostHardwareEnabled;
static EVT_NET_ADAPTER_PRE_PROCESS_OID_REQUEST WxPreprocessOid;
static EVT_WDF_OBJECT_CONTEXT_CLEANUP WxDeviceCleanup;
static EVT_WDF_OBJECT_CONTEXT_CLEANUP WxAdapterCleanup;

static
WDFOBJECT
WxNetAdapterGetParent(
    _In_ NETADAPTER Adapter)
{
    return ((PFN_NETADAPTERGETPARENT)NetFunctions[NetAdapterGetParentTableIndex])(NetDriverGlobals, Adapter);
}

static
WX_ADAPTER_INIT *
WxGetAdapterInit(
    _In_ NETADAPTER_INIT *AdapterInit)
{
    return (WX_ADAPTER_INIT *)((PFN_NETADAPTERINITGETTYPEDCONTEXTWORKER)NetFunctions[NetAdapterInitGetTypedContextWorkerTableIndex])(
        NetDriverGlobals, AdapterInit, WDF_GET_CONTEXT_TYPE_INFO(WX_ADAPTER_INIT));
}

static
WX_DEVICE *
WxTryGetDevice(
    _In_ WDFDEVICE Device)
{
    return (WX_DEVICE *)WdfObjectGetTypedContextWorker(Device, WDF_GET_CONTEXT_TYPE_INFO(WX_DEVICE));
}

static
VOID
WxTlvAppend(
    _Inout_updates_bytes_(Capacity) PUCHAR Buffer,
    _In_ ULONG Capacity,
    _Inout_ PULONG Length,
    _In_ UINT16 Type,
    _In_reads_bytes_(ValueLength) const void *Value,
    _In_ UINT16 ValueLength)
{
    if (*Length + sizeof(UINT16) * 2 + ValueLength > Capacity)
        return;

    RtlCopyMemory(Buffer + *Length, &Type, sizeof(Type));
    RtlCopyMemory(Buffer + *Length + sizeof(UINT16), &ValueLength, sizeof(ValueLength));
    RtlCopyMemory(Buffer + *Length + sizeof(UINT16) * 2, Value, ValueLength);
    *Length += sizeof(UINT16) * 2 + ValueLength;
}

static
VOID
WxTlvFree(
    _Inout_ WX_TLV *Tlv)
{
    if (Tlv->Buffer != NULL)
        ExFreePoolWithTag(Tlv->Buffer, WX_TAG);
    RtlZeroMemory(Tlv, sizeof(*Tlv));
}

static
VOID
WxTlvPut(
    _Inout_ WX_TLV *Tlv,
    _In_reads_bytes_opt_(Size) const void *Data,
    _In_ ULONG Size)
{
    PUCHAR Buffer;
    ULONG Capacity;

    if (Tlv->Failed || Size == 0)
        return;
    if (Data == NULL || Size > MAXUSHORT)
    {
        Tlv->Failed = TRUE;
        return;
    }

    if (Tlv->Capacity - Tlv->Length < Size)
    {
        Capacity = max(Tlv->Capacity * 2, Tlv->Length + Size + 256);
        Buffer = (PUCHAR)ExAllocatePoolZero(NonPagedPoolNx, Capacity, WX_TAG);
        if (Buffer == NULL)
        {
            Tlv->Failed = TRUE;
            return;
        }
        if (Tlv->Length != 0)
            RtlCopyMemory(Buffer, Tlv->Buffer, Tlv->Length);
        if (Tlv->Buffer != NULL)
            ExFreePoolWithTag(Tlv->Buffer, WX_TAG);
        Tlv->Buffer = Buffer;
        Tlv->Capacity = Capacity;
    }

    RtlCopyMemory(Tlv->Buffer + Tlv->Length, Data, Size);
    Tlv->Length += Size;
}

static
VOID
WxTlvPut8(
    _Inout_ WX_TLV *Tlv,
    _In_ UINT8 Value)
{
    WxTlvPut(Tlv, &Value, sizeof(Value));
}

static
VOID
WxTlvPut16(
    _Inout_ WX_TLV *Tlv,
    _In_ UINT16 Value)
{
    WxTlvPut(Tlv, &Value, sizeof(Value));
}

static
VOID
WxTlvPut32(
    _Inout_ WX_TLV *Tlv,
    _In_ UINT32 Value)
{
    WxTlvPut(Tlv, &Value, sizeof(Value));
}

static
ULONG
WxTlvOpen(
    _Inout_ WX_TLV *Tlv,
    _In_ UINT16 Type)
{
    ULONG Offset = Tlv->Length;

    WxTlvPut16(Tlv, Type);
    WxTlvPut16(Tlv, 0);
    return Offset;
}

static
VOID
WxTlvClose(
    _Inout_ WX_TLV *Tlv,
    _In_ ULONG Offset)
{
    ULONG Length;
    UINT16 Value;

    if (Tlv->Failed)
        return;
    Length = Tlv->Length - Offset - 2 * sizeof(UINT16);
    if (Length > MAXUSHORT)
    {
        Tlv->Failed = TRUE;
        return;
    }
    Value = (UINT16)Length;
    RtlCopyMemory(Tlv->Buffer + Offset + sizeof(UINT16), &Value, sizeof(Value));
}

static
VOID
WxTlvAddList(
    _Inout_ WX_TLV *Tlv,
    _In_ UINT16 Type,
    _In_reads_bytes_opt_(Size) const void *Data,
    _In_ ULONG Size)
{
    ULONG Offset;

    if (Data == NULL || Size == 0)
        return;
    Offset = WxTlvOpen(Tlv, Type);
    WxTlvPut(Tlv, Data, Size);
    WxTlvClose(Tlv, Offset);
}

static
NTSTATUS
WxSendCommand(
    _In_ WX_DEVICE *Dev,
    _In_ UINT16 MessageId,
    _In_ UINT16 PortId,
    _In_reads_bytes_(TlvLength) const UCHAR *Tlvs,
    _In_ ULONG TlvLength,
    _In_ UINT16 CompletionId)
{
    WDF_OBJECT_ATTRIBUTES Attributes;
    WDI_MESSAGE_HEADER *Header;
    LARGE_INTEGER Timeout;
    WX_REQUEST *Request;
    WDFOBJECT Object;
    WX_TASK TaskEntry;
    ULONG BufferSize;
    PUCHAR Buffer;
    NTSTATUS Status;
    KIRQL OldIrql;

    NT_ASSERT(KeGetCurrentIrql() == PASSIVE_LEVEL);
    NT_ASSERT(CompletionId != MessageId);

    if (Dev->Config.SendCommand == NULL)
        return STATUS_INVALID_DEVICE_STATE;

    BufferSize = sizeof(WDI_MESSAGE_HEADER) + TlvLength;
    if (BufferSize < WX_RESPONSE_BUFFER_SIZE)
        BufferSize = WX_RESPONSE_BUFFER_SIZE;
    Buffer = (PUCHAR)ExAllocatePoolZero(NonPagedPoolNx, BufferSize, WX_TAG);
    if (Buffer == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    Header = (WDI_MESSAGE_HEADER *)Buffer;
    Header->PortId = PortId;
    Header->TransactionId = (UINT32)InterlockedIncrement(&Dev->NextTransactionId);
    RtlCopyMemory(Buffer + sizeof(WDI_MESSAGE_HEADER), Tlvs, TlvLength);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, WX_REQUEST);
    Attributes.ParentObject = Dev->Device;
    Status = WdfObjectCreate(&Attributes, &Object);
    if (!NT_SUCCESS(Status))
    {
        ExFreePoolWithTag(Buffer, WX_TAG);
        return Status;
    }

    Request = WxGetRequest(Object);
    Request->Buffer = Buffer;
    Request->InputLength = sizeof(WDI_MESSAGE_HEADER) + TlvLength;
    Request->OutputLength = BufferSize;
    Request->MessageId = MessageId;
    Request->Status = STATUS_PENDING;
    KeInitializeEvent(&Request->Done, NotificationEvent, FALSE);

    if (CompletionId != 0)
    {
        TaskEntry.TransactionId = Header->TransactionId;
        TaskEntry.CompletionId = CompletionId;
        TaskEntry.Status = NDIS_STATUS_PENDING;
        KeInitializeEvent(&TaskEntry.Done, NotificationEvent, FALSE);
        KeAcquireSpinLock(&Dev->TaskLock, &OldIrql);
        InsertTailList(&Dev->Tasks, &TaskEntry.Link);
        KeReleaseSpinLock(&Dev->TaskLock, OldIrql);
    }

    Dev->Config.SendCommand(Dev->Device, (WIFIREQUEST)Object);

    Timeout.QuadPart = -(LONGLONG)WX_COMMAND_TIMEOUT_MS * 10000;
    BOOLEAN CommandTimedOut = FALSE;
    if (KeWaitForSingleObject(&Request->Done, Executive, KernelMode, FALSE, &Timeout) == STATUS_TIMEOUT)
    {
        CommandTimedOut = TRUE;
        DbgPrint("WifiCx: command %u (transaction %u) did not complete\n", MessageId, Header->TransactionId);
        Status = STATUS_IO_TIMEOUT;
    }
    else
    {
        Status = Request->Status;
        if (NT_SUCCESS(Status) && Request->BytesWritten >= sizeof(WDI_MESSAGE_HEADER))
            Status = NdisConvertNdisStatusToNtStatus(((WDI_MESSAGE_HEADER *)Request->Buffer)->Status);
    }

    if (CompletionId != 0 && NT_SUCCESS(Status))
    {
        Timeout.QuadPart = -(LONGLONG)WX_TASK_TIMEOUT_MS * 10000;
        if (KeWaitForSingleObject(&TaskEntry.Done, Executive, KernelMode, FALSE, &Timeout) == STATUS_TIMEOUT)
        {
            DbgPrint("WifiCx: task %u (transaction %u) did not complete\n", MessageId, TaskEntry.TransactionId);
            Status = STATUS_IO_TIMEOUT;
        }
        else
        {
            Status = NdisConvertNdisStatusToNtStatus(TaskEntry.Status);
        }
    }

    if (CompletionId != 0)
    {
        KeAcquireSpinLock(&Dev->TaskLock, &OldIrql);
        RemoveEntryList(&TaskEntry.Link);
        KeReleaseSpinLock(&Dev->TaskLock, OldIrql);
    }

    if (!CommandTimedOut || InterlockedExchange(&Request->TimedOut, 1) != 0 ||
        InterlockedCompareExchange(&Request->Completed, 0, 0) != 0 ||
        KeReadStateEvent(&Request->Done))
    {
        ExFreePoolWithTag(Buffer, WX_TAG);
        WdfObjectDelete(Object);
    }

    return Status;
}

static
NDIS_STATUS
WxNtToNdisStatus(
    _In_ NTSTATUS Status)
{
    if (NT_SUCCESS(Status))
        return NDIS_STATUS_SUCCESS;
    if (Status == STATUS_BUFFER_TOO_SMALL || Status == STATUS_BUFFER_OVERFLOW)
        return NDIS_STATUS_BUFFER_TOO_SHORT;
    return (NDIS_STATUS)Status;
}

static
PVOID
WxAcquireEngine(
    _In_ WX_DEVICE *Dev)
{
    PVOID Engine;

    if (!ExAcquireRundownProtection(&Dev->EngineRundown))
        return NULL;
    Engine = InterlockedCompareExchangePointer((PVOID volatile *)&Dev->Engine, NULL, NULL);
    if (Engine == NULL)
        ExReleaseRundownProtection(&Dev->EngineRundown);
    return Engine;
}

static
NDIS_STATUS
NTAPI
WxEngineSendCommand(
    _In_ NDIS_HANDLE TransportContext,
    _Inout_ PNDIS_OID_REQUEST Command)
{
    WX_DEVICE *Dev = (WX_DEVICE *)TransportContext;
    WDF_OBJECT_ATTRIBUTES Attributes;
    WX_REQUEST *Request;
    WDFOBJECT Object;
    ULONG InputLength = Command->DATA.METHOD_INFORMATION.InputBufferLength;
    ULONG OutputLength = Command->DATA.METHOD_INFORMATION.OutputBufferLength;
    ULONG BufferSize = max(InputLength, OutputLength);
    PUCHAR Buffer;
    NTSTATUS Status;

    if (Command->RequestType != NdisRequestMethod || InputLength < sizeof(WDI_MESSAGE_HEADER))
        return NDIS_STATUS_INVALID_PARAMETER;

    Buffer = (PUCHAR)ExAllocatePoolZero(NonPagedPoolNx, BufferSize, WX_TAG);
    if (Buffer == NULL)
        return NDIS_STATUS_RESOURCES;
    RtlCopyMemory(Buffer, Command->DATA.METHOD_INFORMATION.InformationBuffer, InputLength);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, WX_REQUEST);
    Attributes.ParentObject = Dev->Device;
    Status = WdfObjectCreate(&Attributes, &Object);
    if (!NT_SUCCESS(Status))
    {
        ExFreePoolWithTag(Buffer, WX_TAG);
        return NDIS_STATUS_RESOURCES;
    }

    Request = WxGetRequest(Object);
    Request->Buffer = Buffer;
    Request->InputLength = InputLength;
    Request->OutputLength = BufferSize;
    Request->MessageId = (UINT16)(Command->DATA.METHOD_INFORMATION.Oid & 0xFFFF);
    Request->Status = STATUS_PENDING;
    Request->EngineCommand = Command;
    Request->Dev = Dev;
    KeInitializeEvent(&Request->Done, NotificationEvent, FALSE);

    Dev->Config.SendCommand(Dev->Device, (WIFIREQUEST)Object);
    return NDIS_STATUS_PENDING;
}

static
VOID
WxBuildInterfaceTlv(
    _In_ WX_DEVICE *Dev,
    _Inout_ WX_TLV *Tlv)
{
    static const UCHAR Zero[6] = { 0 };
    const WIFI_DEVICE_CAPABILITIES *Caps = &Dev->DeviceCapabilities;
    ULONG Outer;
    ULONG Inner;

    Outer = WxTlvOpen(Tlv, WDI_TLV_INTERFACE_ATTRIBUTES);
    Inner = WxTlvOpen(Tlv, WDI_TLV_INTERFACE_CAPABILITIES);
    WxTlvPut32(Tlv, 1500);
    WxTlvPut32(Tlv, 0);
    WxTlvPut16(Tlv, 0);
    WxTlvPut(Tlv, Zero, sizeof(Zero));
    WxTlvPut32(Tlv, 0);
    WxTlvPut32(Tlv, 0);
    WxTlvPut8(Tlv, Caps->HardwareRadioState);
    WxTlvPut8(Tlv, Caps->SoftwareRadioState);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, Caps->ActionFramesSupported);
    WxTlvPut8(Tlv, Caps->NumRxStreams);
    WxTlvPut8(Tlv, Caps->NumTxStreams);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, Caps->Support_eCSA);
    WxTlvPut8(Tlv, Caps->MACAddressRandomization);
    WxTlvPut(Tlv, &Caps->MACAddressRandomizationMask, sizeof(Caps->MACAddressRandomizationMask));
    WxTlvPut32(Tlv, (UINT32)Caps->BluetoothCoexistenceSupport);
    WxTlvPut8(Tlv, Caps->SupportsNonWdiOidRequests);
    WxTlvPut8(Tlv, Caps->FastTransitionSupported);
    WxTlvPut8(Tlv, Caps->MU_MIMOSupported);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, Caps->BSSTransitionSupported);
    WxTlvPut8(Tlv, 0);
    WxTlvPut8(Tlv, Caps->SAEAuthenticationSupported);
    WxTlvPut8(Tlv, Caps->MBOSupported);
    WxTlvPut8(Tlv, Caps->BeaconReportsImplemented);
    WxTlvClose(Tlv, Inner);
    WxTlvClose(Tlv, Outer);
}

static
VOID
WxEnsureEngine(
    _In_ WX_DEVICE *Dev,
    _In_ NETADAPTER Adapter)
{
    NDIS_WDI_ENGINE_TRANSPORT Transport;
    NDIS_HANDLE NdisHandle;
    WX_TLV Capabilities;
    PVOID Engine = NULL;
    NDIS_STATUS Status;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL ||
        InterlockedCompareExchangePointer((PVOID volatile *)&Dev->Engine, NULL, NULL) != NULL ||
        Dev->EngineFailed)
    {
        return;
    }

    ExAcquireFastMutex(&Dev->EngineMutex);
    if (Dev->Engine == NULL && !Dev->EngineFailed)
    {
        RtlZeroMemory(&Capabilities, sizeof(Capabilities));
        WxBuildInterfaceTlv(Dev, &Capabilities);
        WxTlvPut(&Capabilities, Dev->StationTlv.Buffer, Dev->StationTlv.Length);
        WxTlvPut(&Capabilities, Dev->BandTlv.Buffer, Dev->BandTlv.Length);
        WxTlvPut(&Capabilities, Dev->PhyTlv.Buffer, Dev->PhyTlv.Length);

        RtlZeroMemory(&Transport, sizeof(Transport));
        Transport.Size = sizeof(Transport);
        Transport.WdiVersion = Dev->Config.WdiVersion;
        Transport.Context = Dev;
        Transport.SendCommand = WxEngineSendCommand;

        NdisHandle = ((PFN_NETADAPTERWDMGETNDISHANDLE)NetFunctions[NetAdapterWdmGetNdisHandleTableIndex])(
            NetDriverGlobals, Adapter);
        Status = Capabilities.Failed ? NDIS_STATUS_RESOURCES
                                     : NdisWdiEngineCreate(NdisHandle, &Transport, WX_DEFAULT_PORT_ID,
                                                           Capabilities.Buffer, Capabilities.Length, &Engine);
        WxTlvFree(&Capabilities);
        if (Status != NDIS_STATUS_SUCCESS)
        {
            DbgPrint("WifiCx: WDI engine creation failed 0x%08lx\n", Status);
            Dev->EngineFailed = TRUE;
        }
        else
        {
            InterlockedExchangePointer((PVOID volatile *)&Dev->Engine, Engine);
        }
    }
    ExReleaseFastMutex(&Dev->EngineMutex);
}

static
VOID
WxDestroyEngine(
    _In_ WX_DEVICE *Dev)
{
    PVOID Engine;

    ExWaitForRundownProtectionRelease(&Dev->EngineRundown);
    Engine = InterlockedExchangePointer((PVOID volatile *)&Dev->Engine, NULL);
    if (Engine != NULL)
        NdisWdiEngineDestroy(Engine);
}

static
BOOLEAN
WxIsDot11Oid(
    _In_ NDIS_OID Oid)
{
    return (Oid & 0xFF000000U) == 0x0D000000U || (Oid & 0xFF000000U) == 0x0E000000U;
}

static
VOID
NTAPI
WxPreprocessOid(
    _In_ NETADAPTER Adapter,
    _In_ NDIS_OID_REQUEST *Request,
    _In_ WDFCONTEXT DispatchContext)
{
    WDFOBJECT Parent = WxNetAdapterGetParent(Adapter);
    WX_DEVICE *Dev = Parent != NULL ? WxTryGetDevice((WDFDEVICE)Parent) : NULL;
    NDIS_STATUS Status;
    PVOID Engine;

    if (Dev != NULL && Dev->StationAdapter == Adapter && WxIsDot11Oid(Request->DATA.QUERY_INFORMATION.Oid))
    {
        WxEnsureEngine(Dev, Adapter);
        Engine = WxAcquireEngine(Dev);
        if (Engine != NULL)
        {
            Status = NdisWdiEngineOidRequest(Engine, Request);
            ExReleaseRundownProtection(&Dev->EngineRundown);
            if (Status != NDIS_STATUS_PENDING)
            {
                ((PFN_NETADAPTERCOMPLETEOIDREQUEST)NetFunctions[NetAdapterCompleteOidRequestTableIndex])(
                    NetDriverGlobals, Adapter, Request, Status);
            }
            return;
        }
    }

    ((PFN_NETADAPTERDISPATCHPREPROCESSEDOIDREQUEST)NetFunctions[NetAdapterDispatchPreprocessedOidRequestTableIndex])(
        NetDriverGlobals, Adapter, Request, DispatchContext);
}

static
VOID
WxAdapterCleanup(
    _In_ WDFOBJECT Object)
{
    WX_ADAPTER *Context = WxGetAdapter(Object);
    WX_DEVICE *Dev = WxTryGetDevice(Context->Device);

    if (Dev == NULL || Dev->StationAdapter != (NETADAPTER)Object)
        return;
    WxDestroyEngine(Dev);
    Dev->StationAdapter = NULL;
}

static
VOID
WxFreeWifiDirectCopies(
    _Inout_ WX_DEVICE *Dev)
{
    if (Dev->WifiDirectUnicastCopy != NULL)
    {
        ExFreePoolWithTag(Dev->WifiDirectUnicastCopy, WX_TAG);
        Dev->WifiDirectUnicastCopy = NULL;
    }
    if (Dev->WifiDirectMulticastCopy != NULL)
    {
        ExFreePoolWithTag(Dev->WifiDirectMulticastCopy, WX_TAG);
        Dev->WifiDirectMulticastCopy = NULL;
    }
    if (Dev->WifiDirectInterfaceAddressesCopy != NULL)
    {
        ExFreePoolWithTag(Dev->WifiDirectInterfaceAddressesCopy, WX_TAG);
        Dev->WifiDirectInterfaceAddressesCopy = NULL;
    }
    Dev->WifiDirectCapabilities.UnicastAlgorithms = NULL;
    Dev->WifiDirectCapabilities.NumSupportedUnicastAlgorithms = 0;
    Dev->WifiDirectCapabilities.MulticastDataAlgorithms = NULL;
    Dev->WifiDirectCapabilities.NumSupportedMulticastDataAlgorithms = 0;
    Dev->WifiDirectCapabilities.InterfaceAddressList = NULL;
    Dev->WifiDirectCapabilities.NumInterfaceAddresses = 0;
}

static
VOID
WxFreePowerAndWakeLists(
    _Inout_ WX_DEVICE *Dev)
{
    if (Dev->PowerOffloads.Flink != NULL)
    {
        while (!IsListEmpty(&Dev->PowerOffloads))
        {
            PLIST_ENTRY Entry = RemoveHeadList(&Dev->PowerOffloads);
            ExFreePoolWithTag(CONTAINING_RECORD(Entry, WX_POWER_OFFLOAD, Link), WX_TAG);
        }
    }
    Dev->PowerOffloadCount = 0;

    if (Dev->WakeSources.Flink != NULL)
    {
        while (!IsListEmpty(&Dev->WakeSources))
        {
            PLIST_ENTRY Entry = RemoveHeadList(&Dev->WakeSources);
            ExFreePoolWithTag(CONTAINING_RECORD(Entry, WX_WAKE_SOURCE, Link), WX_TAG);
        }
    }
    Dev->WakeSourceCount = 0;
}

static
VOID
WxDeviceCleanup(
    _In_ WDFOBJECT Object)
{
    WX_DEVICE *Dev = WxTryGetDevice((WDFDEVICE)Object);

    if (Dev == NULL)
        return;
    WxDestroyEngine(Dev);
    WxFreeWifiDirectCopies(Dev);
    WxFreePowerAndWakeLists(Dev);
    WxTlvFree(&Dev->StationTlv);
    WxTlvFree(&Dev->BandTlv);
    WxTlvFree(&Dev->PhyTlv);
}

static
NTSTATUS
WxInitializeAdapterState(
    _In_ WX_DEVICE *Dev)
{
    static const UCHAR BarMap[][3] =
    {
        { 0, 0, 0 },
        { 1, 24, 1 },
        { 25, 49, 2 },
        { 50, 74, 3 },
        { 75, 100, 4 },
    };
    UCHAR Tlvs[64];
    ULONG Length = 0;
    UCHAR PldrSupport = FALSE;
    UCHAR RadioOn = 1;
    NTSTATUS Status;

    WxTlvAppend(Tlvs, sizeof(Tlvs), &Length, WDI_TLV_LINK_QUALITY_BAR_MAP, BarMap, sizeof(BarMap));
    if (Dev->Config.WdiVersion >= WDI_VERSION_1_0_10)
        WxTlvAppend(Tlvs, sizeof(Tlvs), &Length, WDI_TLV_PLDR_SUPPORT, &PldrSupport, sizeof(PldrSupport));
    Status = WxSendCommand(Dev, WDI_SET_ADAPTER_CONFIGURATION, WDI_PORT_ID_ADAPTER, Tlvs, Length, 0);
    if (!NT_SUCCESS(Status))
        return Status;

    Length = 0;
    WxTlvAppend(Tlvs, sizeof(Tlvs), &Length, WDI_TLV_RADIO_STATE_PARAMETERS, &RadioOn, sizeof(RadioOn));
    return WxSendCommand(Dev, WDI_TASK_SET_RADIO_STATE, WDI_PORT_ID_ADAPTER, Tlvs, Length, WDI_INDICATION_SET_RADIO_STATE_COMPLETE);
}

static
NTSTATUS
WxEvtPostD0EntryPostHardwareEnabled(
    _In_ WDFDEVICE Device,
    _In_ WDF_POWER_DEVICE_STATE PreviousState)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    WDF_OBJECT_ATTRIBUTES Attributes;
    NETADAPTER_INIT *AdapterInit;
    NETADAPTEREXT_INIT *ExtensionInit;
    WX_ADAPTER_INIT *InitContext;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(PreviousState);
    NT_ASSERT(KeGetCurrentIrql() == PASSIVE_LEVEL);

    if (Dev == NULL || Dev->Config.CreateAdapter == NULL)
        return STATUS_INVALID_DEVICE_STATE;

    if (Dev->StationAdapter != NULL)
        return STATUS_SUCCESS;

    AdapterInit = NetAdapterInitAllocate(Device);
    if (AdapterInit == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, WX_ADAPTER_INIT);
    Status = ((PFN_NETADAPTERINITALLOCATECONTEXT)NetFunctions[NetAdapterInitAllocateContextTableIndex])(
        NetDriverGlobals, AdapterInit, &Attributes, (void **)&InitContext);
    if (!NT_SUCCESS(Status))
    {
        NetAdapterInitFree(AdapterInit);
        return Status;
    }
    InitContext->Type = WIFI_ADAPTER_EXTENSIBLE_STATION;

    ExtensionInit = ((PFN_NETADAPTEREXTENSIONINITALLOCATE)NetFunctions[NetAdapterExtensionInitAllocateTableIndex])(
        NetDriverGlobals, AdapterInit);
    if (ExtensionInit == NULL)
    {
        NetAdapterInitFree(AdapterInit);
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    ((PFN_NETADAPTEREXTENSIONINITSETOIDREQUESTPREPROCESSCALLBACK)
        NetFunctions[NetAdapterExtensionInitSetOidRequestPreprocessCallbackTableIndex])(
        NetDriverGlobals, ExtensionInit, WxPreprocessOid);
    NT_ASSERT(ReadPointerAcquire(&Dev->Engine) == NULL);
    ExReInitializeRundownProtection(&Dev->EngineRundown);
    Dev->EngineFailed = FALSE;

    Dev->CreatingAdapterInit = AdapterInit;
    Dev->CreatingAdapterType = InitContext->Type;
    Status = Dev->Config.CreateAdapter(Device, AdapterInit);
    Dev->CreatingAdapterInit = NULL;
    NetAdapterInitFree(AdapterInit);
    if (Dev->StationAdapter == NULL)
        ExWaitForRundownProtectionRelease(&Dev->EngineRundown);
    if (!NT_SUCCESS(Status))
    {
        DbgPrint("WifiCx: EvtWifiDeviceCreateAdapter failed 0x%08lx\n", Status);
        return Status;
    }

    if (Dev->StationAdapter == NULL)
    {
        DbgPrint("WifiCx: the station adapter was not initialized with WifiAdapterInitialize\n");
        return STATUS_INVALID_DEVICE_STATE;
    }

    Status = WxInitializeAdapterState(Dev);
    if (!NT_SUCCESS(Status))
        return Status;

    Status = NetAdapterStart(Dev->StationAdapter);
    if (!NT_SUCCESS(Status))
        DbgPrint("WifiCx: NetAdapterStart failed 0x%08lx\n", Status);
    return Status;
}

static
NTSTATUS
NTAPI
WxDeviceInitConfig(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _Inout_ PWDFDEVICE_INIT DeviceInit)
{
    WDFCX_PNPPOWER_EVENT_CALLBACKS Callbacks;
    PWDFCXDEVICE_INIT CxInit;

    UNREFERENCED_PARAMETER(DriverGlobals);

    CxInit = WdfCxDeviceInitAllocate(DeviceInit);
    if (CxInit == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    WDFCX_PNPPOWER_EVENT_CALLBACKS_INIT(&Callbacks);
    Callbacks.EvtCxDevicePostD0EntryPostHardwareEnabled = WxEvtPostD0EntryPostHardwareEnabled;
    WdfCxDeviceInitSetPnpPowerEventCallbacks(CxInit, &Callbacks);
    return STATUS_SUCCESS;
}

static
ULONG
NTAPI
WxDeviceGetOsWdiVersion(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    UNREFERENCED_PARAMETER(Device);
    return WDI_VERSION_LATEST;
}

#define WX_STORE_CAPABILITIES(_Field, _Capabilities)                                      \
    do {                                                                                  \
        WX_DEVICE *Dev_ = WxTryGetDevice(Device);                                         \
        if (Dev_ == NULL || (_Capabilities) == NULL)                                      \
            return STATUS_INVALID_PARAMETER;                                              \
        RtlZeroMemory(&Dev_->_Field, sizeof(Dev_->_Field));                               \
        RtlCopyMemory(&Dev_->_Field, (_Capabilities),                                     \
                      min((_Capabilities)->Size, (ULONG)sizeof(Dev_->_Field)));           \
        return STATUS_SUCCESS;                                                            \
    } while (0)

static
NTSTATUS
WxTlvResult(
    _Inout_ WX_TLV *Tlv)
{
    if (!Tlv->Failed)
        return STATUS_SUCCESS;
    WxTlvFree(Tlv);
    return STATUS_INSUFFICIENT_RESOURCES;
}

static
NTSTATUS
NTAPI
WxDeviceSetDeviceCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ CONST WIFI_DEVICE_CAPABILITIES *Capabilities)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    WX_STORE_CAPABILITIES(DeviceCapabilities, Capabilities);
}

static
NTSTATUS
NTAPI
WxDeviceSetStationCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ CONST WIFI_STATION_CAPABILITIES *Capabilities)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    ULONG Offset;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Dev == NULL || Capabilities == NULL)
        return STATUS_INVALID_PARAMETER;

    WxTlvFree(&Dev->StationTlv);
    Offset = WxTlvOpen(&Dev->StationTlv, WDI_TLV_STATION_ATTRIBUTES);
    WxTlvAddList(&Dev->StationTlv, WDI_TLV_UNICAST_ALGORITHM_LIST, Capabilities->UnicastAlgorithmsList,
                 Capabilities->NumSupportedUnicastAlgorithms * sizeof(DOT11_AUTH_CIPHER_PAIR));
    WxTlvAddList(&Dev->StationTlv, WDI_TLV_MULTICAST_DATA_ALGORITHM_LIST, Capabilities->MulticastDataAlgorithmsList,
                 Capabilities->NumSupportedMulticastDataAlgorithms * sizeof(DOT11_AUTH_CIPHER_PAIR));
    WxTlvClose(&Dev->StationTlv, Offset);
    return WxTlvResult(&Dev->StationTlv);
}

static
NTSTATUS
NTAPI
WxDeviceSetWiFiDirectCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ CONST WIFI_WIFIDIRECT_CAPABILITIES *Capabilities)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    PDOT11_AUTH_CIPHER_PAIR UnicastCopy = NULL;
    PDOT11_AUTH_CIPHER_PAIR MulticastCopy = NULL;
    WDI_MAC_ADDRESS *AddressCopy = NULL;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Dev == NULL || Capabilities == NULL)
        return STATUS_INVALID_PARAMETER;

    if ((Capabilities->NumSupportedUnicastAlgorithms != 0 && Capabilities->UnicastAlgorithms == NULL) ||
        (Capabilities->NumSupportedMulticastDataAlgorithms != 0 && Capabilities->MulticastDataAlgorithms == NULL) ||
        (Capabilities->NumInterfaceAddresses != 0 && Capabilities->InterfaceAddressList == NULL))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Capabilities->NumSupportedUnicastAlgorithms > 1024 ||
        Capabilities->NumSupportedMulticastDataAlgorithms > 1024 ||
        Capabilities->NumInterfaceAddresses > 64)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Capabilities->NumSupportedUnicastAlgorithms != 0)
    {
        SIZE_T Bytes = Capabilities->NumSupportedUnicastAlgorithms * sizeof(DOT11_AUTH_CIPHER_PAIR);
        UnicastCopy = (PDOT11_AUTH_CIPHER_PAIR)ExAllocatePoolZero(NonPagedPoolNx, Bytes, WX_TAG);
        if (UnicastCopy == NULL)
            return STATUS_INSUFFICIENT_RESOURCES;
        RtlCopyMemory(UnicastCopy, Capabilities->UnicastAlgorithms, Bytes);
    }

    if (Capabilities->NumSupportedMulticastDataAlgorithms != 0)
    {
        SIZE_T Bytes = Capabilities->NumSupportedMulticastDataAlgorithms * sizeof(DOT11_AUTH_CIPHER_PAIR);
        MulticastCopy = (PDOT11_AUTH_CIPHER_PAIR)ExAllocatePoolZero(NonPagedPoolNx, Bytes, WX_TAG);
        if (MulticastCopy == NULL)
        {
            if (UnicastCopy != NULL)
                ExFreePoolWithTag(UnicastCopy, WX_TAG);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        RtlCopyMemory(MulticastCopy, Capabilities->MulticastDataAlgorithms, Bytes);
    }

    if (Capabilities->NumInterfaceAddresses != 0)
    {
        SIZE_T Bytes = Capabilities->NumInterfaceAddresses * sizeof(WDI_MAC_ADDRESS);
        AddressCopy = (WDI_MAC_ADDRESS *)ExAllocatePoolZero(NonPagedPoolNx, Bytes, WX_TAG);
        if (AddressCopy == NULL)
        {
            if (UnicastCopy != NULL)
                ExFreePoolWithTag(UnicastCopy, WX_TAG);
            if (MulticastCopy != NULL)
                ExFreePoolWithTag(MulticastCopy, WX_TAG);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        RtlCopyMemory(AddressCopy, Capabilities->InterfaceAddressList, Bytes);
    }

    WxFreeWifiDirectCopies(Dev);
    RtlZeroMemory(&Dev->WifiDirectCapabilities, sizeof(Dev->WifiDirectCapabilities));
    RtlCopyMemory(&Dev->WifiDirectCapabilities, Capabilities,
                  min(Capabilities->Size, (ULONG)sizeof(Dev->WifiDirectCapabilities)));
    Dev->WifiDirectUnicastCopy = UnicastCopy;
    Dev->WifiDirectMulticastCopy = MulticastCopy;
    Dev->WifiDirectInterfaceAddressesCopy = AddressCopy;
    Dev->WifiDirectCapabilities.UnicastAlgorithms = UnicastCopy;
    Dev->WifiDirectCapabilities.MulticastDataAlgorithms = MulticastCopy;
    Dev->WifiDirectCapabilities.InterfaceAddressList = AddressCopy;
    return STATUS_SUCCESS;
}

static
NTSTATUS
NTAPI
WxDeviceSetBandCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ CONST WIFI_BAND_CAPABILITIES *Capabilities)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    ULONG Outer;
    ULONG Inner;
    ULONG i;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Dev == NULL || Capabilities == NULL || (Capabilities->NumBands != 0 && Capabilities->BandInfoList == NULL))
        return STATUS_INVALID_PARAMETER;

    WxTlvFree(&Dev->BandTlv);
    for (i = 0; i < Capabilities->NumBands; i++)
    {
        const WIFI_BAND_INFO *Band = &Capabilities->BandInfoList[i];

        Outer = WxTlvOpen(&Dev->BandTlv, WDI_TLV_BAND_INFO);
        Inner = WxTlvOpen(&Dev->BandTlv, WDI_TLV_BAND_CAPABILITIES);
        WxTlvPut32(&Dev->BandTlv, (UINT32)Band->BandID);
        WxTlvPut8(&Dev->BandTlv, Band->BandState);
        WxTlvClose(&Dev->BandTlv, Inner);
        WxTlvAddList(&Dev->BandTlv, WDI_TLV_CHANNEL_LIST, Band->ValidChannelTypes,
                     Band->NumValidChannelTypes * sizeof(WDI_CHANNEL_MAPPING_ENTRY));
        WxTlvAddList(&Dev->BandTlv, WDI_TLV_PHY_TYPE_LIST, Band->ValidPhyTypeList,
                     Band->NumValidPhyTypes * sizeof(WDI_PHY_TYPE));
        WxTlvClose(&Dev->BandTlv, Outer);
    }
    return WxTlvResult(&Dev->BandTlv);
}

static
NTSTATUS
NTAPI
WxDeviceSetPhyCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ CONST WIFI_PHY_CAPABILITIES *Capabilities)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    ULONG Outer;
    ULONG Inner;
    ULONG i;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Dev == NULL || Capabilities == NULL || (Capabilities->NumPhyTypes != 0 && Capabilities->PhyInfoList == NULL))
        return STATUS_INVALID_PARAMETER;

    WxTlvFree(&Dev->PhyTlv);
    for (i = 0; i < Capabilities->NumPhyTypes; i++)
    {
        Outer = WxTlvOpen(&Dev->PhyTlv, WDI_TLV_PHY_INFO);
        Inner = WxTlvOpen(&Dev->PhyTlv, WDI_TLV_PHY_CAPABILITIES);
        WxTlvPut32(&Dev->PhyTlv, (UINT32)Capabilities->PhyInfoList[i].PhyType);
        WxTlvClose(&Dev->PhyTlv, Inner);
        WxTlvClose(&Dev->PhyTlv, Outer);
    }
    return WxTlvResult(&Dev->PhyTlv);
}

static
NTSTATUS
NTAPI
WxDeviceInitialize(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ WIFI_DEVICE_CONFIG *Config)
{
    WDF_OBJECT_ATTRIBUTES Attributes;
    WX_DEVICE *Dev;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Config == NULL || Config->Size < sizeof(WIFI_DEVICE_CONFIG) ||
        Config->SendCommand == NULL || Config->CreateAdapter == NULL)
    {
        return STATUS_INVALID_PARAMETER;
    }

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, WX_DEVICE);
    Attributes.EvtCleanupCallback = WxDeviceCleanup;
    Status = WdfObjectAllocateContext(Device, &Attributes, (PVOID *)&Dev);
    if (!NT_SUCCESS(Status))
        return Status;

    Dev->Device = Device;
    RtlCopyMemory(&Dev->Config, Config, sizeof(WIFI_DEVICE_CONFIG));
    KeInitializeSpinLock(&Dev->TaskLock);
    InitializeListHead(&Dev->Tasks);
    InitializeListHead(&Dev->PowerOffloads);
    InitializeListHead(&Dev->WakeSources);
    Dev->NextPortId = WX_DEFAULT_PORT_ID;
    ExInitializeFastMutex(&Dev->EngineMutex);
    ExInitializeRundownProtection(&Dev->EngineRundown);
    ExWaitForRundownProtectionRelease(&Dev->EngineRundown);
    return STATUS_SUCCESS;
}

static
VOID
NTAPI
WxDeviceReceiveIndication(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _In_ UINT16 MessageId,
    _In_ WDFMEMORY Data)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);
    NDIS_STATUS_INDICATION Indication;
    WDI_MESSAGE_HEADER *Header;
    PLIST_ENTRY Entry;
    PVOID Engine;
    size_t Length;
    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Dev == NULL || Data == NULL)
        return;

    Header = (WDI_MESSAGE_HEADER *)WdfMemoryGetBuffer(Data, &Length);
    if (Header == NULL || Length < sizeof(WDI_MESSAGE_HEADER))
        return;

    if (Header->TransactionId != 0)
    {
        BOOLEAN Matched = FALSE;

        KeAcquireSpinLock(&Dev->TaskLock, &OldIrql);
        for (Entry = Dev->Tasks.Flink; Entry != &Dev->Tasks; Entry = Entry->Flink)
        {
            WX_TASK *Task = CONTAINING_RECORD(Entry, WX_TASK, Link);

            if (Task->TransactionId == Header->TransactionId && Task->CompletionId == MessageId)
            {
                Task->Status = Header->Status;
                KeSetEvent(&Task->Done, IO_NO_INCREMENT, FALSE);
                Matched = TRUE;
                break;
            }
        }
        KeReleaseSpinLock(&Dev->TaskLock, OldIrql);
        if (Matched)
            return;
    }

    Engine = WxAcquireEngine(Dev);
    if (Engine == NULL)
        return;

    RtlZeroMemory(&Indication, sizeof(Indication));
    Indication.Header.Type = NDIS_OBJECT_TYPE_STATUS_INDICATION;
    Indication.Header.Revision = NDIS_STATUS_INDICATION_REVISION_1;
    Indication.Header.Size = NDIS_SIZEOF_STATUS_INDICATION_REVISION_1;
    Indication.StatusCode = WDI_DEFINE_INDICATION(MessageId);
    Indication.StatusBuffer = Header;
    Indication.StatusBufferSize = (ULONG)Length;
    NdisWdiEngineIndicateStatus(Engine, &Indication);
    ExReleaseRundownProtection(&Dev->EngineRundown);
}

static
NTSTATUS
NTAPI
WxAdapterInitialize(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter)
{
    WDF_OBJECT_ATTRIBUTES Attributes;
    WX_ADAPTER *Context;
    WDFOBJECT Parent;
    WX_DEVICE *Dev;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(DriverGlobals);

    Parent = WxNetAdapterGetParent(Adapter);
    Dev = Parent ? WxTryGetDevice((WDFDEVICE)Parent) : NULL;
    if (Dev == NULL || Dev->CreatingAdapterInit == NULL)
        return STATUS_INVALID_DEVICE_STATE;

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&Attributes, WX_ADAPTER);
    Attributes.EvtCleanupCallback = WxAdapterCleanup;
    Status = WdfObjectAllocateContext(Adapter, &Attributes, (PVOID *)&Context);
    if (!NT_SUCCESS(Status))
        return Status;

    Context->Device = Dev->Device;
    Context->Type = Dev->CreatingAdapterType;
    if (Context->Type == WIFI_ADAPTER_EXTENSIBLE_STATION && Dev->StationAdapter == NULL)
    {
        Context->PortId = WX_DEFAULT_PORT_ID;
        Dev->StationAdapter = Adapter;
    }
    else
    {
        Context->PortId = (ULONG)InterlockedIncrement(&Dev->NextPortId);
    }
    return STATUS_SUCCESS;
}

static
PVOID
NTAPI
WxRequestGetInOutBuffer(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIREQUEST Request,
    _Out_opt_ UINT *InputBufferLength,
    _Out_opt_ UINT *OutBufferLength)
{
    WX_REQUEST *Context = WxGetRequest((WDFOBJECT)Request);

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (InputBufferLength)
        *InputBufferLength = Context->InputLength;
    if (OutBufferLength)
        *OutBufferLength = Context->OutputLength;
    return Context->Buffer;
}

static
UINT16
NTAPI
WxRequestGetMessageId(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIREQUEST Request)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    return WxGetRequest((WDFOBJECT)Request)->MessageId;
}

static
VOID
NTAPI
WxRequestSetBytesNeeded(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIREQUEST Request,
    _In_ UINT BytesNeeded)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    WxGetRequest((WDFOBJECT)Request)->BytesNeeded = BytesNeeded;
}

static
VOID
NTAPI
WxRequestComplete(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIREQUEST Request,
    _In_ NTSTATUS NtStatus,
    _In_ UINT BytesWritten)
{
    WX_REQUEST *Context = WxGetRequest((WDFOBJECT)Request);
    struct _WX_DEVICE *Dev;
    PVOID Engine;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Context->EngineCommand == NULL)
    {
        Context->Status = NtStatus;
        Context->BytesWritten = BytesWritten;
        InterlockedExchange(&Context->Completed, 1);
        KeSetEvent(&Context->Done, IO_NO_INCREMENT, FALSE);
        if (InterlockedCompareExchange(&Context->TimedOut, 0, 0) != 0)
        {
            ExFreePoolWithTag(Context->Buffer, WX_TAG);
            WdfObjectDelete((WDFOBJECT)Request);
        }
        return;
    }

    Dev = Context->Dev;
    Engine = WxAcquireEngine(Dev);
    if (Engine != NULL)
    {
        if (BytesWritten > Context->OutputLength)
            BytesWritten = Context->OutputLength;
        NdisWdiEngineCommandComplete(Engine, Context->EngineCommand, WxNtToNdisStatus(NtStatus),
                                     Context->Buffer, BytesWritten, Context->BytesNeeded);
        ExReleaseRundownProtection(&Dev->EngineRundown);
    }
    ExFreePoolWithTag(Context->Buffer, WX_TAG);
    WdfObjectDelete((WDFOBJECT)Request);
}

static
VOID
NTAPI
WxAdapterPowerOffloadSetRsnRekeyCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter,
    _In_ CONST WIFI_ADAPTER_POWER_OFFLOAD_RSN_REKEY_CAPABILITIES *Capabilities)
{
    WX_ADAPTER *Context;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Adapter == NULL || Capabilities == NULL ||
        Capabilities->Size < sizeof(WIFI_ADAPTER_POWER_OFFLOAD_RSN_REKEY_CAPABILITIES))
    {
        return;
    }

    Context = WxGetAdapter(Adapter);
    if (Context == NULL)
        return;

    RtlZeroMemory(&Context->RsnRekeyCapabilities, sizeof(Context->RsnRekeyCapabilities));
    RtlCopyMemory(&Context->RsnRekeyCapabilities, Capabilities,
                  min(Capabilities->Size, (ULONG)sizeof(Context->RsnRekeyCapabilities)));
}

static
VOID
NTAPI
WxAdapterSetWakeCapabilities(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter,
    _In_ CONST WIFI_ADAPTER_WAKE_CAPABILITIES *Capabilities)
{
    WX_ADAPTER *Context;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Adapter == NULL || Capabilities == NULL ||
        Capabilities->Size < sizeof(WIFI_ADAPTER_WAKE_CAPABILITIES))
    {
        return;
    }

    Context = WxGetAdapter(Adapter);
    if (Context == NULL)
        return;

    RtlZeroMemory(&Context->WakeCapabilities, sizeof(Context->WakeCapabilities));
    RtlCopyMemory(&Context->WakeCapabilities, Capabilities,
                  min(Capabilities->Size, (ULONG)sizeof(Context->WakeCapabilities)));
}

static
VOID
NTAPI
WxAdapterReportWakeReason(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter,
    _In_ WIFI_WAKE_REASON_TYPE Reason)
{
    WX_ADAPTER *Context;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Adapter == NULL)
        return;

    Context = WxGetAdapter(Adapter);
    if (Context != NULL)
        Context->LastWakeReason = Reason;
}

static
NTSTATUS
NTAPI
WxDirectDeviceCreate(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIDIRECT_DEVICE_INIT *WifiDirectDeviceInit,
    _In_opt_ WDF_OBJECT_ATTRIBUTES *WifiDirectDeviceAttributes,
    _Out_ WIFIDIRECTDEVICE *WifiDirectDevice)
{
    WIFIDIRECT_DEVICE_INIT_INTERNAL *Init = (WIFIDIRECT_DEVICE_INIT_INTERNAL *)WifiDirectDeviceInit;
    WDF_OBJECT_ATTRIBUTES LocalAttributes;
    WX_DIRECT_DEVICE *Direct;
    WX_DEVICE *Dev;
    WDFOBJECT Object;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (WifiDirectDevice == NULL)
        return STATUS_INVALID_PARAMETER;
    *WifiDirectDevice = NULL;

    if (Init == NULL || Init->ParentDevice == NULL)
        return STATUS_INVALID_PARAMETER;

    Dev = WxTryGetDevice(Init->ParentDevice);
    if (Dev == NULL)
        return STATUS_INVALID_DEVICE_STATE;

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&LocalAttributes, WX_DIRECT_DEVICE);
    LocalAttributes.ParentObject = Init->ParentDevice;
    if (WifiDirectDeviceAttributes != NULL && WifiDirectDeviceAttributes->ParentObject != NULL)
        LocalAttributes.ParentObject = WifiDirectDeviceAttributes->ParentObject;

    Status = WdfObjectCreate(&LocalAttributes, &Object);
    if (!NT_SUCCESS(Status))
        return Status;

    if (WifiDirectDeviceAttributes != NULL && WifiDirectDeviceAttributes->ContextTypeInfo != NULL)
    {
        Status = WdfObjectAllocateContext(Object, WifiDirectDeviceAttributes, NULL);
        if (!NT_SUCCESS(Status))
        {
            WdfObjectDelete(Object);
            return Status;
        }
    }

    Direct = WxGetDirectDevice(Object);
    Direct->ParentDevice = Init->ParentDevice;
    Direct->PortId = Init->PortId != 0 ? Init->PortId : (ULONG)InterlockedIncrement(&Dev->NextPortId);
    Direct->Initialized = FALSE;

    *WifiDirectDevice = (WIFIDIRECTDEVICE)Object;
    return STATUS_SUCCESS;
}

static
NTSTATUS
NTAPI
WxDirectDeviceInitialize(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIDIRECTDEVICE WifiDirectDevice)
{
    WX_DIRECT_DEVICE *Direct;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (WifiDirectDevice == NULL)
        return STATUS_INVALID_PARAMETER;

    Direct = WxGetDirectDevice((WDFOBJECT)WifiDirectDevice);
    if (Direct == NULL || Direct->ParentDevice == NULL)
        return STATUS_INVALID_DEVICE_STATE;

    Direct->Initialized = TRUE;
    return STATUS_SUCCESS;
}

static
ULONG
NTAPI
WxAdapterGetPortId(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    return WxGetAdapter(Adapter)->PortId;
}

static
WIFI_ADAPTER_TYPE
NTAPI
WxAdapterInitGetType(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER_INIT *AdapterInit)
{
    WX_ADAPTER_INIT *Context;

    UNREFERENCED_PARAMETER(DriverGlobals);

    Context = WxGetAdapterInit(AdapterInit);
    return Context ? Context->Type : WIFI_ADAPTER_EXTENSIBLE_STATION;
}

static
WIFI_ADAPTER_TYPE
NTAPI
WxAdapterGetType(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    return WxGetAdapter(Adapter)->Type;
}

static
ULONG
NTAPI
WxDirectDeviceGetPortId(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIDIRECTDEVICE WifiDirectDevice)
{
    WX_DIRECT_DEVICE *Direct;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (WifiDirectDevice == NULL)
        return 0;

    Direct = WxGetDirectDevice((WDFOBJECT)WifiDirectDevice);
    return Direct ? Direct->PortId : 0;
}

static
void
NTAPI
WxAdapterInitAddTxDemux(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER_INIT *Adapter,
    _In_ CONST WIFI_ADAPTER_TX_DEMUX *Demux)
{
    NET_ADAPTER_TX_DEMUX NetDemux;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Adapter == NULL || Demux == NULL || Demux->Range == 0 ||
        (Demux->Type != WifiAdapterTxDemuxTypePeerAddress && Demux->Type != WifiAdapterTxDemuxTypeWmmInfo))
    {
        return;
    }

    RtlZeroMemory(&NetDemux, sizeof(NetDemux));
    NetDemux.Size = sizeof(NetDemux);
    NetDemux.Type = (NET_ADAPTER_TX_DEMUX_TYPE)Demux->Type;
    NetDemux.Range = Demux->Range;
    ((PFN_NETADAPTERINITADDTXDEMUX)NetFunctions[NetAdapterInitAddTxDemuxTableIndex])(NetDriverGlobals, Adapter, &NetDemux);
}

static
NET_EUI48_ADDRESS
NTAPI
WxTxQueueGetDemuxPeerAddress(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETPACKETQUEUE Queue)
{
    NET_EUI48_ADDRESS Address;

    UNREFERENCED_PARAMETER(DriverGlobals);

    RtlZeroMemory(&Address, sizeof(Address));
    ((PFN_NETTXQUEUEGETDEMUXPEERADDRESSV2)NetFunctions[NetTxQueueGetDemuxPeerAddressV2TableIndex])(
        NetDriverGlobals, Queue, &Address);
    return Address;
}

static
UINT8
NTAPI
WxTxQueueGetDemuxWmmInfo(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETPACKETQUEUE Queue)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    return ((PFN_NETTXQUEUEGETDEMUXWMMINFO)NetFunctions[NetTxQueueGetDemuxWmmInfoTableIndex])(NetDriverGlobals, Queue);
}

static
void
NTAPI
WxAdapterAddPeer(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter,
    _In_ CONST NET_EUI48_ADDRESS *Address)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    ((PFN_NETADAPTERWIFIPEER)NetFunctions[NetAdapterWifiAddPeerTableIndex])(NetDriverGlobals, Adapter, Address);
}

static
void
NTAPI
WxAdapterRemovePeer(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ NETADAPTER Adapter,
    _In_ CONST NET_EUI48_ADDRESS *Address)
{
    UNREFERENCED_PARAMETER(DriverGlobals);
    ((PFN_NETADAPTERWIFIPEER)NetFunctions[NetAdapterWifiRemovePeerTableIndex])(NetDriverGlobals, Adapter, Address);
}

static
WIFI_POWER_OFFLOAD_TYPE
NTAPI
WxPowerOffloadGetType(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIPOWEROFFLOAD WifiPowerOffload)
{
    const WX_POWER_OFFLOAD *Offload = (const WX_POWER_OFFLOAD *)WifiPowerOffload;

    UNREFERENCED_PARAMETER(DriverGlobals);

    return Offload ? Offload->Type : (WIFI_POWER_OFFLOAD_TYPE)0;
}

static
NETADAPTER
NTAPI
WxPowerOffloadGetAdapter(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIPOWEROFFLOAD WifiPowerOffload)
{
    const WX_POWER_OFFLOAD *Offload = (const WX_POWER_OFFLOAD *)WifiPowerOffload;

    UNREFERENCED_PARAMETER(DriverGlobals);

    return Offload ? Offload->Adapter : NULL;
}

static
void
NTAPI
WxPowerOffloadGet80211RSNRekeyParameters(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIPOWEROFFLOAD WifiPowerOffload,
    _Inout_ WIFI_POWER_OFFLOAD_80211RSNREKEY_PARAMETERS *Parameters)
{
    const WX_POWER_OFFLOAD *Offload = (const WX_POWER_OFFLOAD *)WifiPowerOffload;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Offload == NULL || Parameters == NULL ||
        Offload->Type != WifiPowerOffloadType80211RsnRekey ||
        Parameters->Size < sizeof(WIFI_POWER_OFFLOAD_80211RSNREKEY_PARAMETERS))
    {
        return;
    }

    RtlCopyMemory(Parameters, &Offload->Params.RsnRekey,
                  min(Parameters->Size, (ULONG)sizeof(Offload->Params.RsnRekey)));
}

static
void
NTAPI
WxDeviceGetPowerOffloadList(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _Inout_ WIFI_POWER_OFFLOAD_LIST *List)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Size < sizeof(WIFI_POWER_OFFLOAD_LIST))
        return;

    RtlZeroMemory(List->Reserved, sizeof(List->Reserved));
    if (Dev != NULL)
    {
        List->Reserved[0] = Dev;
        List->Reserved[1] = (void *)(ULONG_PTR)Dev->PowerOffloadCount;
    }
}

static
SIZE_T
NTAPI
WxPowerOffloadListGetCount(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ CONST WIFI_POWER_OFFLOAD_LIST *List)
{
    WX_DEVICE *Dev;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Reserved[0] == NULL)
        return 0;

    Dev = (WX_DEVICE *)List->Reserved[0];
    return (SIZE_T)Dev->PowerOffloadCount;
}

static
WIFIPOWEROFFLOAD
NTAPI
WxPowerOffloadListGetElement(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ CONST WIFI_POWER_OFFLOAD_LIST *List,
    _In_ SIZE_T Index)
{
    WX_DEVICE *Dev;
    PLIST_ENTRY Entry;
    SIZE_T Current = 0;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Reserved[0] == NULL)
        return NULL;

    Dev = (WX_DEVICE *)List->Reserved[0];
    if (Dev->PowerOffloads.Flink == NULL || Index >= Dev->PowerOffloadCount)
        return NULL;

    for (Entry = Dev->PowerOffloads.Flink; Entry != &Dev->PowerOffloads; Entry = Entry->Flink)
    {
        if (Current == Index)
            return (WIFIPOWEROFFLOAD)CONTAINING_RECORD(Entry, WX_POWER_OFFLOAD, Link);
        Current++;
    }
    return NULL;
}

static
WIFI_WAKE_SOURCE_TYPE
NTAPI
WxWakeSourceGetType(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIWAKESOURCE WakeSource)
{
    const WX_WAKE_SOURCE *Source = (const WX_WAKE_SOURCE *)WakeSource;

    UNREFERENCED_PARAMETER(DriverGlobals);

    return Source ? Source->Type : (WIFI_WAKE_SOURCE_TYPE)0;
}

static
NETADAPTER
NTAPI
WxWakeSourceGetAdapter(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIWAKESOURCE WakeSource)
{
    const WX_WAKE_SOURCE *Source = (const WX_WAKE_SOURCE *)WakeSource;

    UNREFERENCED_PARAMETER(DriverGlobals);

    return Source ? Source->Adapter : NULL;
}

static
void
NTAPI
WxDeviceGetWakeSourceList(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WDFDEVICE Device,
    _Inout_ WIFI_WAKE_SOURCE_LIST *List)
{
    WX_DEVICE *Dev = WxTryGetDevice(Device);

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Size < sizeof(WIFI_WAKE_SOURCE_LIST))
        return;

    RtlZeroMemory(List->Reserved, sizeof(List->Reserved));
    if (Dev != NULL)
    {
        List->Reserved[0] = Dev;
        List->Reserved[1] = (void *)(ULONG_PTR)Dev->WakeSourceCount;
    }
}

static
SIZE_T
NTAPI
WxWakeSourceListGetCount(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ CONST WIFI_WAKE_SOURCE_LIST *List)
{
    WX_DEVICE *Dev;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Reserved[0] == NULL)
        return 0;

    Dev = (WX_DEVICE *)List->Reserved[0];
    return (SIZE_T)Dev->WakeSourceCount;
}

static
WIFIWAKESOURCE
NTAPI
WxWakeSourceListGetElement(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ CONST WIFI_WAKE_SOURCE_LIST *List,
    _In_ SIZE_T Index)
{
    WX_DEVICE *Dev;
    PLIST_ENTRY Entry;
    SIZE_T Current = 0;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (List == NULL || List->Reserved[0] == NULL)
        return NULL;

    Dev = (WX_DEVICE *)List->Reserved[0];
    if (Dev->WakeSources.Flink == NULL || Index >= Dev->WakeSourceCount)
        return NULL;

    for (Entry = Dev->WakeSources.Flink; Entry != &Dev->WakeSources; Entry = Entry->Flink)
    {
        if (Current == Index)
            return (WIFIWAKESOURCE)CONTAINING_RECORD(Entry, WX_WAKE_SOURCE, Link);
        Current++;
    }
    return NULL;
}

static
void
NTAPI
WxPowerOffloadGetActionFrameWakePatternParameters(
    _In_ PWIFI_DRIVER_GLOBALS DriverGlobals,
    _In_ WIFIPOWEROFFLOAD WifiPowerOffload,
    _Inout_ WIFI_POWER_OFFLOAD_ACTION_FRAME_WAKE_PATTERN_PARAMETERS *Parameters)
{
    const WX_POWER_OFFLOAD *Offload = (const WX_POWER_OFFLOAD *)WifiPowerOffload;

    UNREFERENCED_PARAMETER(DriverGlobals);

    if (Offload == NULL || Parameters == NULL ||
        Offload->Type != WifiPowerOffloadTypeWakeOnIncomingActionFrame ||
        Parameters->Size < sizeof(WIFI_POWER_OFFLOAD_ACTION_FRAME_WAKE_PATTERN_PARAMETERS))
    {
        return;
    }

    RtlCopyMemory(Parameters, &Offload->Params.ActionFrame,
                  min(Parameters->Size, (ULONG)sizeof(Offload->Params.ActionFrame)));
}

static PVOID const WxFunctions[] =
{
    (PVOID)WxDeviceInitConfig,
    (PVOID)WxDeviceGetOsWdiVersion,
    (PVOID)WxDeviceSetDeviceCapabilities,
    (PVOID)WxDeviceSetStationCapabilities,
    (PVOID)WxDeviceSetWiFiDirectCapabilities,
    (PVOID)WxDeviceSetBandCapabilities,
    (PVOID)WxDeviceSetPhyCapabilities,
    (PVOID)WxDeviceInitialize,
    (PVOID)WxDeviceReceiveIndication,
    (PVOID)WxAdapterInitialize,
    (PVOID)WxRequestGetInOutBuffer,
    (PVOID)WxRequestGetMessageId,
    (PVOID)WxRequestSetBytesNeeded,
    (PVOID)WxRequestComplete,
    (PVOID)WxAdapterPowerOffloadSetRsnRekeyCapabilities,
    (PVOID)WxAdapterSetWakeCapabilities,
    (PVOID)WxAdapterReportWakeReason,
    (PVOID)WxDirectDeviceCreate,
    (PVOID)WxDirectDeviceInitialize,
    (PVOID)WxAdapterGetPortId,
    (PVOID)WxAdapterInitGetType,
    (PVOID)WxAdapterGetType,
    (PVOID)WxDirectDeviceGetPortId,
    (PVOID)WxAdapterInitAddTxDemux,
    (PVOID)WxTxQueueGetDemuxPeerAddress,
    (PVOID)WxTxQueueGetDemuxWmmInfo,
    (PVOID)WxAdapterAddPeer,
    (PVOID)WxAdapterRemovePeer,
    (PVOID)WxPowerOffloadGetType,
    (PVOID)WxPowerOffloadGetAdapter,
    (PVOID)WxPowerOffloadGet80211RSNRekeyParameters,
    (PVOID)WxDeviceGetPowerOffloadList,
    (PVOID)WxPowerOffloadListGetCount,
    (PVOID)WxPowerOffloadListGetElement,
    (PVOID)WxWakeSourceGetType,
    (PVOID)WxWakeSourceGetAdapter,
    (PVOID)WxDeviceGetWakeSourceList,
    (PVOID)WxWakeSourceListGetCount,
    (PVOID)WxWakeSourceListGetElement,
    (PVOID)WxPowerOffloadGetActionFrameWakePatternParameters,
};

C_ASSERT(RTL_NUMBER_OF(WxFunctions) == WifiFunctionTableNumEntries);

static
NTSTATUS
NTAPI
WxBindClient(
    _In_ PWDF_CLASS_BIND_INFO ClassBindInfo,
    _In_ PWDF_COMPONENT_GLOBALS ClientGlobals)
{
    if (ClassBindInfo == NULL || ClassBindInfo->Size < sizeof(WDF_CLASS_BIND_INFO))
        return STATUS_INVALID_PARAMETER;

    if (ClassBindInfo->Version.Major != WIFI_VERSION_MAJOR ||
        ClassBindInfo->Version.Minor > WIFI_VERSION_MINOR ||
        ClassBindInfo->FunctionTable == NULL ||
        ClassBindInfo->FunctionTableCount > RTL_NUMBER_OF(WxFunctions))
    {
        return STATUS_NOT_SUPPORTED;
    }

    RtlCopyMemory(ClassBindInfo->FunctionTable, WxFunctions,
                  ClassBindInfo->FunctionTableCount * sizeof(WxFunctions[0]));
    if (ClassBindInfo->ClassBindInfo != NULL)
        *(PVOID *)ClassBindInfo->ClassBindInfo = ClientGlobals;
    return STATUS_SUCCESS;
}

static
VOID
NTAPI
WxUnbindClient(
    _In_ PWDF_CLASS_BIND_INFO ClassBindInfo,
    _In_ PWDF_COMPONENT_GLOBALS ClientGlobals)
{
    UNREFERENCED_PARAMETER(ClientGlobals);

    if (ClassBindInfo != NULL && ClassBindInfo->ClassBindInfo != NULL)
        *(PVOID *)ClassBindInfo->ClassBindInfo = NULL;
}

static WDF_CLASS_LIBRARY_INFO WxLibraryInfo =
{
    sizeof(WDF_CLASS_LIBRARY_INFO),
    { WIFI_VERSION_MAJOR, WIFI_VERSION_MINOR, 0 },
    NULL,
    NULL,
    WxBindClient,
    WxUnbindClient,
};

extern "C"
NTSTATUS
NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    DECLARE_CONST_UNICODE_STRING(Sddl, L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
    UNICODE_STRING Name = RTL_CONSTANT_STRING(L"\\Device\\WiFiCx");
    NET_DRIVER_EXTENSION_CONFIG ExtensionConfig;
    WDF_DRIVER_CONFIG Config;
    PWDFDEVICE_INIT DeviceInit;
    WDFDRIVER Driver;
    WDFDEVICE Control;
    NTSTATUS Status;

    WDF_DRIVER_CONFIG_INIT(&Config, NULL);
    Config.DriverInitFlags = WdfDriverInitNonPnpDriver;
    Config.DriverPoolTag = WX_TAG;
    Status = WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &Config, &Driver);
    if (!NT_SUCCESS(Status))
        return Status;

    RtlZeroMemory(&ExtensionConfig, sizeof(ExtensionConfig));
    ExtensionConfig.Size = sizeof(ExtensionConfig);
    ExtensionConfig.AllowNetAdapterCreation = FALSE;
    Status = ((PFN_NETDRIVEREXTENSIONINITIALIZE)NetFunctions[NetDriverExtensionInitializeTableIndex])(
        NetDriverGlobals, Driver, &ExtensionConfig);
    if (!NT_SUCCESS(Status))
        return Status;

    DeviceInit = WdfControlDeviceInitAllocate(Driver, &Sddl);
    if (DeviceInit == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    Status = WdfDeviceInitAssignName(DeviceInit, &Name);
    if (NT_SUCCESS(Status))
        Status = WdfDeviceCreate(&DeviceInit, WDF_NO_OBJECT_ATTRIBUTES, &Control);
    if (!NT_SUCCESS(Status))
    {
        if (DeviceInit != NULL)
            WdfDeviceInitFree(DeviceInit);
        return Status;
    }
    WdfControlFinishInitializing(Control);

    return WdfRegisterClassLibrary(&WxLibraryInfo, RegistryPath, &Name);
}
