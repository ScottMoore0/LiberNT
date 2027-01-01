/*
 * PROJECT:     LiberNT Realtek RTL8852BU/RTL8832BU Native 802.11 USB Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     USB control/bulk transport and AX TX/RX descriptor framing
 * COPYRIGHT:   Copyright 2026 LiberNT
 *              Copyright (c) 2019-2024 Realtek Corporation (BSD-3-Clause, see COPYING.rtw89)
 */

#include "rtw8852bu.h"

#define NDEBUG
#include <debug.h>

VOID
RtwuEncodeVendorRegAddress(
    _In_ ULONG RegAddr,
    _Out_ PUSHORT Value,
    _Out_ PUSHORT Index)
{
    /* RTL8852BU vendor request 0x05 places low 16 bits in wValue and high 16 bits in wIndex. */
    *Value = (USHORT)(RegAddr & 0xFFFFUL);
    *Index = (USHORT)((RegAddr >> 16) & 0xFFFFUL);
}

RTWU_PIPE_ROLE
RtwuClassifyEndpoint(
    _In_ UCHAR EndpointAddress,
    _In_ UCHAR Attributes,
    _In_ ULONG OutIndex)
{
    if ((Attributes & USB_ENDPOINT_TYPE_MASK) != USB_ENDPOINT_TYPE_BULK)
        return RtwuPipeUnknown;

    if (USB_ENDPOINT_DIRECTION_IN(EndpointAddress))
        return RtwuPipeRxIn;

    switch (OutIndex)
    {
        case 0: return RtwuPipeTxBe;
        case 1: return RtwuPipeTxBk;
        case 2: return RtwuPipeTxVi;
        case 3: return RtwuPipeTxVo;
        case 4: return RtwuPipeTxHi;
        case 5: return RtwuPipeTxH2c;
        default: return RtwuPipeTxBe;
    }
}

VOID
RtwuBuildTxDesc(
    _Out_writes_bytes_(RTWU_TXD_BODY_LEN) PUCHAR Desc,
    _In_ ULONG FrameLength,
    _In_ UCHAR DmaChannel,
    _In_ BOOLEAN IncludeWdInfo)
{
    ULONG Dw0;

    RtlZeroMemory(Desc, RTWU_TXD_BODY_LEN);
    Dw0 = (FrameLength & RTWU_TXD_DW0_PKT_SIZE_MASK) |
          (((ULONG)DmaChannel << RTWU_TXD_DW0_CH_DMA_SHIFT) & RTWU_TXD_DW0_CH_DMA_MASK) |
          RTWU_TXD_DW0_WD_PAGE;
    if (IncludeWdInfo)
        Dw0 |= RTWU_TXD_DW0_WDINFO_EN;

    Desc[0] = (UCHAR)(Dw0 & 0xFF);
    Desc[1] = (UCHAR)((Dw0 >> 8) & 0xFF);
    Desc[2] = (UCHAR)((Dw0 >> 16) & 0xFF);
    Desc[3] = (UCHAR)((Dw0 >> 24) & 0xFF);
}

BOOLEAN
RtwuParseRxDesc(
    _In_reads_bytes_(BufferLength) const UCHAR *Buffer,
    _In_ ULONG BufferLength,
    _Out_ RTWU_RX_DESC_INFO *Info)
{
    ULONG Dw0;
    ULONG Offset;

    RtlZeroMemory(Info, sizeof(*Info));
    if (Buffer == NULL || BufferLength < RTWU_RXD_BODY_LEN)
        return FALSE;

    Dw0 = (ULONG)Buffer[0] |
          ((ULONG)Buffer[1] << 8) |
          ((ULONG)Buffer[2] << 16) |
          ((ULONG)Buffer[3] << 24);

    Info->PacketLength = Dw0 & RTWU_RXD_DW0_PKT_SIZE_MASK;
    Info->ShiftBytes = (Dw0 & RTWU_RXD_DW0_SHIFT_MASK) >> RTWU_RXD_DW0_SHIFT_SHIFT;
    Info->DrvInfoBytes = ((Dw0 & RTWU_RXD_DW0_DRV_INFO_MASK) >> RTWU_RXD_DW0_DRV_INFO_SHIFT) * 8;
    Info->PacketType = (UCHAR)((Dw0 & RTWU_RXD_DW0_PKT_TYPE_MASK) >> RTWU_RXD_DW0_PKT_TYPE_SHIFT);

    Offset = RTWU_RXD_BODY_LEN + Info->DrvInfoBytes + Info->ShiftBytes;
    if (Offset > BufferLength || Info->PacketLength > BufferLength - Offset)
        return FALSE;

    Info->PayloadOffset = Offset;
    return TRUE;
}

static NTSTATUS
RtwuSubmitUrbSync(
    _In_ PRTWU_ADAPTER Adapter,
    _Inout_ PURB Urb)
{
    IO_STATUS_BLOCK IoStatus;
    PIO_STACK_LOCATION Stack;
    KEVENT Event;
    PIRP Irp;
    NTSTATUS Status;

    ASSERT(KeGetCurrentIrql() == PASSIVE_LEVEL);
    if (!Adapter->LowerDeviceObject)
        return STATUS_INVALID_DEVICE_STATE;

    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    Irp = IoBuildDeviceIoControlRequest(IOCTL_INTERNAL_USB_SUBMIT_URB,
                                        Adapter->LowerDeviceObject,
                                        NULL, 0, NULL, 0,
                                        TRUE, &Event, &IoStatus);
    if (!Irp)
        return STATUS_INSUFFICIENT_RESOURCES;

    Stack = IoGetNextIrpStackLocation(Irp);
    Stack->Parameters.Others.Argument1 = Urb;

    Status = IoCallDriver(Adapter->LowerDeviceObject, Irp);
    if (Status == STATUS_PENDING)
    {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
        Status = IoStatus.Status;
    }
    return Status;
}

NTSTATUS
RtwuUsbVendorRead(
    _In_ PRTWU_ADAPTER Adapter,
    _In_ ULONG RegAddr,
    _Out_writes_bytes_(Length) PVOID Buffer,
    _In_ USHORT Length)
{
    USHORT Value, Index;
    PVOID Bounce;
    URB Urb;
    NTSTATUS Status;

    if (Length == 0 || Length > RTWU_USB_MAX_VENDOR_LEN)
        return STATUS_INVALID_PARAMETER;

    Bounce = ExAllocatePoolZero(NonPagedPool, Length, RTWU_TAG);
    if (!Bounce)
        return STATUS_INSUFFICIENT_RESOURCES;

    RtwuEncodeVendorRegAddress(RegAddr, &Value, &Index);
    RtlZeroMemory(&Urb, sizeof(Urb));
    Urb.UrbControlVendorClassRequest.Hdr.Length = sizeof(struct _URB_CONTROL_VENDOR_OR_CLASS_REQUEST);
    Urb.UrbControlVendorClassRequest.Hdr.Function = URB_FUNCTION_VENDOR_DEVICE;
    Urb.UrbControlVendorClassRequest.TransferFlags = USBD_TRANSFER_DIRECTION_IN | USBD_SHORT_TRANSFER_OK;
    Urb.UrbControlVendorClassRequest.Request = RTWU_USB_CMD_REQ;
    Urb.UrbControlVendorClassRequest.Value = Value;
    Urb.UrbControlVendorClassRequest.Index = Index;
    Urb.UrbControlVendorClassRequest.TransferBuffer = Bounce;
    Urb.UrbControlVendorClassRequest.TransferBufferLength = Length;

    Status = RtwuSubmitUrbSync(Adapter, &Urb);
    if (NT_SUCCESS(Status))
    {
        if (Urb.UrbControlVendorClassRequest.TransferBufferLength != Length)
            Status = STATUS_DEVICE_DATA_ERROR;
        else
            RtlCopyMemory(Buffer, Bounce, Length);
    }

    ExFreePoolWithTag(Bounce, RTWU_TAG);
    return Status;
}

NTSTATUS
RtwuUsbVendorWrite(
    _In_ PRTWU_ADAPTER Adapter,
    _In_ ULONG RegAddr,
    _In_reads_bytes_(Length) const VOID *Buffer,
    _In_ USHORT Length)
{
    USHORT Value, Index;
    PVOID Bounce;
    URB Urb;
    NTSTATUS Status;

    if (Length == 0 || Length > RTWU_USB_MAX_VENDOR_LEN)
        return STATUS_INVALID_PARAMETER;

    Bounce = ExAllocatePoolZero(NonPagedPool, Length, RTWU_TAG);
    if (!Bounce)
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlCopyMemory(Bounce, Buffer, Length);

    RtwuEncodeVendorRegAddress(RegAddr, &Value, &Index);
    RtlZeroMemory(&Urb, sizeof(Urb));
    Urb.UrbControlVendorClassRequest.Hdr.Length = sizeof(struct _URB_CONTROL_VENDOR_OR_CLASS_REQUEST);
    Urb.UrbControlVendorClassRequest.Hdr.Function = URB_FUNCTION_VENDOR_DEVICE;
    Urb.UrbControlVendorClassRequest.TransferFlags = USBD_TRANSFER_DIRECTION_OUT;
    Urb.UrbControlVendorClassRequest.Request = RTWU_USB_CMD_REQ;
    Urb.UrbControlVendorClassRequest.Value = Value;
    Urb.UrbControlVendorClassRequest.Index = Index;
    Urb.UrbControlVendorClassRequest.TransferBuffer = Bounce;
    Urb.UrbControlVendorClassRequest.TransferBufferLength = Length;

    Status = RtwuSubmitUrbSync(Adapter, &Urb);
    ExFreePoolWithTag(Bounce, RTWU_TAG);
    return Status;
}

UCHAR RtwuRead8(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr)
{
    UCHAR Val = 0xFF;
    (VOID)RtwuUsbVendorRead(Adapter, RegAddr, &Val, sizeof(Val));
    return Val;
}

USHORT RtwuRead16(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr)
{
    USHORT Val = 0xFFFF;
    (VOID)RtwuUsbVendorRead(Adapter, RegAddr, &Val, sizeof(Val));
    return Val;
}

ULONG RtwuRead32(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr)
{
    ULONG Val = 0xFFFFFFFFUL;
    (VOID)RtwuUsbVendorRead(Adapter, RegAddr, &Val, sizeof(Val));
    return Val;
}

VOID RtwuWrite8(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ UCHAR Value)
{
    (VOID)RtwuUsbVendorWrite(Adapter, RegAddr, &Value, sizeof(Value));
}

VOID RtwuWrite16(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ USHORT Value)
{
    (VOID)RtwuUsbVendorWrite(Adapter, RegAddr, &Value, sizeof(Value));
}

VOID RtwuWrite32(_In_ PRTWU_ADAPTER Adapter, _In_ ULONG RegAddr, _In_ ULONG Value)
{
    (VOID)RtwuUsbVendorWrite(Adapter, RegAddr, &Value, sizeof(Value));
}

NTSTATUS
RtwuUsbBulkWriteSync(
    _In_ PRTWU_ADAPTER Adapter,
    _In_ USBD_PIPE_HANDLE Pipe,
    _In_reads_bytes_(Length) const VOID *Buffer,
    _In_ ULONG Length)
{
    PVOID Bounce;
    URB Urb;
    NTSTATUS Status;

    if (!Pipe || !Buffer || Length == 0)
        return STATUS_INVALID_PARAMETER;

    Bounce = ExAllocatePoolZero(NonPagedPool, Length, RTWU_TAG);
    if (!Bounce)
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlCopyMemory(Bounce, Buffer, Length);

    RtlZeroMemory(&Urb, sizeof(Urb));
    UsbBuildInterruptOrBulkTransferRequest(&Urb,
                                           sizeof(struct _URB_BULK_OR_INTERRUPT_TRANSFER),
                                           Pipe,
                                           Bounce,
                                           NULL,
                                           Length,
                                           USBD_TRANSFER_DIRECTION_OUT,
                                           NULL);
    Status = RtwuSubmitUrbSync(Adapter, &Urb);
    ExFreePoolWithTag(Bounce, RTWU_TAG);
    return Status;
}

NTSTATUS
RtwuUsbSelectConfiguration(
    _Inout_ PRTWU_ADAPTER Adapter)
{
    USB_CONFIGURATION_DESCRIPTOR Header;
    PUSB_CONFIGURATION_DESCRIPTOR Config = NULL;
    PUSB_INTERFACE_DESCRIPTOR InterfaceDesc;
    USBD_INTERFACE_LIST_ENTRY InterfaceList[2];
    PURB SelectUrb = NULL;
    URB DescUrb;
    NTSTATUS Status;
    ULONG i, OutIdx = 0;

    RtlZeroMemory(&Header, sizeof(Header));
    RtlZeroMemory(&DescUrb, sizeof(DescUrb));
    UsbBuildGetDescriptorRequest(&DescUrb,
                                 sizeof(struct _URB_CONTROL_DESCRIPTOR_REQUEST),
                                 USB_CONFIGURATION_DESCRIPTOR_TYPE,
                                 0, 0, &Header, NULL, sizeof(Header), NULL);
    Status = RtwuSubmitUrbSync(Adapter, &DescUrb);
    if (!NT_SUCCESS(Status) || Header.wTotalLength < sizeof(Header))
        return NT_SUCCESS(Status) ? STATUS_DEVICE_DATA_ERROR : Status;

    Config = (PUSB_CONFIGURATION_DESCRIPTOR)ExAllocatePoolZero(NonPagedPool, Header.wTotalLength, RTWU_TAG);
    if (!Config)
        return STATUS_INSUFFICIENT_RESOURCES;

    RtlZeroMemory(&DescUrb, sizeof(DescUrb));
    UsbBuildGetDescriptorRequest(&DescUrb,
                                 sizeof(struct _URB_CONTROL_DESCRIPTOR_REQUEST),
                                 USB_CONFIGURATION_DESCRIPTOR_TYPE,
                                 0, 0, Config, NULL, Header.wTotalLength, NULL);
    Status = RtwuSubmitUrbSync(Adapter, &DescUrb);
    if (!NT_SUCCESS(Status))
        goto Cleanup;

    InterfaceDesc = USBD_ParseConfigurationDescriptorEx(Config, Config, -1, -1, -1, -1, -1);
    if (!InterfaceDesc)
    {
        Status = STATUS_DEVICE_CONFIGURATION_ERROR;
        goto Cleanup;
    }

    RtlZeroMemory(InterfaceList, sizeof(InterfaceList));
    InterfaceList[0].InterfaceDescriptor = InterfaceDesc;

    SelectUrb = USBD_CreateConfigurationRequestEx(Config, InterfaceList);
    if (!SelectUrb)
    {
        Status = STATUS_INSUFFICIENT_RESOURCES;
        goto Cleanup;
    }

    Status = RtwuSubmitUrbSync(Adapter, SelectUrb);
    if (!NT_SUCCESS(Status))
        goto Cleanup;

    Adapter->ConfigurationHandle = SelectUrb->UrbSelectConfiguration.ConfigurationHandle;
    if (InterfaceList[0].Interface != NULL)
    {
        PUSBD_INTERFACE_INFORMATION Info = InterfaceList[0].Interface;
        Adapter->InterfaceInfo = (PUSBD_INTERFACE_INFORMATION)ExAllocatePoolZero(NonPagedPool, Info->Length, RTWU_TAG);
        if (!Adapter->InterfaceInfo)
        {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            goto Cleanup;
        }
        RtlCopyMemory(Adapter->InterfaceInfo, Info, Info->Length);

        for (i = 0; i < Info->NumberOfPipes; ++i)
        {
            PUSBD_PIPE_INFORMATION Pipe = &Info->Pipes[i];
            if (Pipe->PipeType != UsbdPipeTypeBulk)
                continue;
            if (USB_ENDPOINT_DIRECTION_IN(Pipe->EndpointAddress))
            {
                if (!Adapter->Pipes.RxInPipe)
                {
                    Adapter->Pipes.RxInPipe = Pipe->PipeHandle;
                    Adapter->Pipes.RxInEp = Pipe->EndpointAddress;
                }
            }
            else if (OutIdx < RTWU_MAX_BULK_OUT_PIPES)
            {
                Adapter->Pipes.TxPipes[OutIdx] = Pipe->PipeHandle;
                Adapter->Pipes.TxEps[OutIdx] = Pipe->EndpointAddress;
                OutIdx++;
            }
        }
        Adapter->Pipes.TxPipeCount = OutIdx;
        if (OutIdx > 0)
        {
            Adapter->Pipes.H2cPipe = Adapter->Pipes.TxPipes[OutIdx - 1];
            Adapter->Pipes.H2cEp = Adapter->Pipes.TxEps[OutIdx - 1];
        }
    }

    if (!Adapter->Pipes.RxInPipe || Adapter->Pipes.TxPipeCount == 0)
        Status = STATUS_DEVICE_CONFIGURATION_ERROR;

Cleanup:
    if (SelectUrb)
        ExFreePool(SelectUrb);
    if (Config)
        ExFreePoolWithTag(Config, RTWU_TAG);
    return Status;
}

VOID
RtwuUsbReleaseConfiguration(
    _Inout_ PRTWU_ADAPTER Adapter)
{
    if (Adapter->ConfigurationHandle && Adapter->LowerDeviceObject)
    {
        URB Urb;
        RtlZeroMemory(&Urb, sizeof(Urb));
        UsbBuildSelectConfigurationRequest(&Urb, sizeof(struct _URB_SELECT_CONFIGURATION), NULL);
        (VOID)RtwuSubmitUrbSync(Adapter, &Urb);
        Adapter->ConfigurationHandle = NULL;
    }
    if (Adapter->InterfaceInfo)
    {
        ExFreePoolWithTag(Adapter->InterfaceInfo, RTWU_TAG);
        Adapter->InterfaceInfo = NULL;
    }
    RtlZeroMemory(&Adapter->Pipes, sizeof(Adapter->Pipes));
}
