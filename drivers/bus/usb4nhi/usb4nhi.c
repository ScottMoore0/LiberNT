/*
 * PROJECT:     LiberNT USB4 / Thunderbolt Native Host Interface Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WDM bus driver entry for USB4 Host Interface (PCI\CC_0C0340)
 */

#include <ntddk.h>
#include "usb4nhi.h"

static VOID NTAPI Usb4NhiUnload(_In_ PDRIVER_OBJECT DriverObject) { UNREFERENCED_PARAMETER(DriverObject); }

static NTSTATUS NTAPI Usb4NhiAddDevice(_In_ PDRIVER_OBJECT DriverObject, _In_ PDEVICE_OBJECT Pdo)
{
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(Pdo);
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
    UNREFERENCED_PARAMETER(RegistryPath);
    DriverObject->DriverUnload = Usb4NhiUnload;
    DriverObject->DriverExtension->AddDevice = Usb4NhiAddDevice;
    return STATUS_SUCCESS;
}
