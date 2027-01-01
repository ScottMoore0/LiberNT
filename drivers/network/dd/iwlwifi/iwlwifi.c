/*
 * PROJECT:     LiberNT Intel Wi-Fi 6/6E/7 (iwlwifi) Core Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     NDIS 6.20 Native 802.11 miniport entry for Intel AX200/AX210/BE200
 */

#include <ndis.h>
#include "iwlwifi.h"

static NDIS_HANDLE IwlMiniportHandle = NULL;

static NDIS_STATUS NTAPI IwlInitEx(_In_ NDIS_HANDLE h, _In_ NDIS_HANDLE c, _In_ PNDIS_MINIPORT_INIT_PARAMETERS p)
{ UNREFERENCED_PARAMETER(h); UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(p); return NDIS_STATUS_ADAPTER_NOT_FOUND; }
static VOID NTAPI IwlHaltEx(_In_ NDIS_HANDLE c, _In_ NDIS_HALT_ACTION a) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(a); }
static VOID NTAPI IwlUnload(_In_ PDRIVER_OBJECT d) { UNREFERENCED_PARAMETER(d); if (IwlMiniportHandle) { NdisMDeregisterMiniportDriver(IwlMiniportHandle); IwlMiniportHandle = NULL; } }
static NDIS_STATUS NTAPI IwlPause(_In_ NDIS_HANDLE c, _In_ PNDIS_MINIPORT_PAUSE_PARAMETERS p) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(p); return NDIS_STATUS_SUCCESS; }
static NDIS_STATUS NTAPI IwlRestart(_In_ NDIS_HANDLE c, _In_ PNDIS_MINIPORT_RESTART_PARAMETERS p) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(p); return NDIS_STATUS_SUCCESS; }
static NDIS_STATUS NTAPI IwlOid(_In_ NDIS_HANDLE c, _In_ PNDIS_OID_REQUEST r) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(r); return NDIS_STATUS_NOT_SUPPORTED; }
static VOID NTAPI IwlSend(_In_ NDIS_HANDLE c, _In_ PNET_BUFFER_LIST n, _In_ NDIS_PORT_NUMBER p, _In_ ULONG f) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(n); UNREFERENCED_PARAMETER(p); UNREFERENCED_PARAMETER(f); }
static VOID NTAPI IwlRet(_In_ NDIS_HANDLE c, _In_ PNET_BUFFER_LIST n, _In_ ULONG f) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(n); UNREFERENCED_PARAMETER(f); }
static VOID NTAPI IwlCancelSend(_In_ NDIS_HANDLE c, _In_ PVOID id) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(id); }
static VOID NTAPI IwlCancelOid(_In_ NDIS_HANDLE c, _In_ PVOID id) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(id); }
static VOID NTAPI IwlShutdown(_In_ NDIS_HANDLE c, _In_ NDIS_SHUTDOWN_ACTION a) { UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(a); }

NTSTATUS NTAPI
DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS Chars;
    NDIS_STATUS Status;

    NdisZeroMemory(&Chars, sizeof(Chars));
    Chars.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    Chars.Header.Size = NDIS_SIZEOF_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Chars.Header.Revision = NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Chars.MajorNdisVersion = 6;
    Chars.MinorNdisVersion = 20;
    Chars.InitializeHandlerEx = IwlInitEx;
    Chars.HaltHandlerEx = IwlHaltEx;
    Chars.UnloadHandler = IwlUnload;
    Chars.PauseHandler = IwlPause;
    Chars.RestartHandler = IwlRestart;
    Chars.OidRequestHandler = IwlOid;
    Chars.SendNetBufferListsHandler = IwlSend;
    Chars.ReturnNetBufferListsHandler = IwlRet;
    Chars.CancelSendHandler = IwlCancelSend;
    Chars.CancelOidRequestHandler = IwlCancelOid;
    Chars.ShutdownHandlerEx = IwlShutdown;

    Status = NdisMRegisterMiniportDriver(DriverObject, RegistryPath, NULL, &Chars, &IwlMiniportHandle);
    return (Status == NDIS_STATUS_SUCCESS) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
}
