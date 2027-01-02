/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 1.2 (2D + VirGL/Venus 3D) platform provider for the WDDM engine
 */

#include "softgpu.h"
#include "softgpu_2d_core.h"
#include "viogpu3d_proto.h"
#include "virtio_pci.h"
#include "virgl_escape.h"

#define VIOGPU3D_TAG                '3GoV'
#define VIOGPU3D_DEFAULT_WIDTH      1280u
#define VIOGPU3D_DEFAULT_HEIGHT     720u
#define VIOGPU3D_MAX_WIDTH          3840u
#define VIOGPU3D_MAX_HEIGHT         2160u
#define VIOGPU3D_SCANOUT_ID         0u
#define VIOGPU3D_DMA_PAGES          4u
#define VIOGPU3D_DMA_DESC_OFF       0x0000u
#define VIOGPU3D_DMA_AVAIL_OFF      0x1000u
#define VIOGPU3D_DMA_USED_OFF       0x2000u
#define VIOGPU3D_DMA_REQ_OFF        0x3000u
#define VIOGPU3D_DMA_RESP_OFF       0x3800u
#define VIOGPU3D_DMA_BUF_MAX        0x0800u
#define VIOGPU3D_POLL_LIMIT         200000u
#define VIOGPU3D_MAX_BARS           6u
#define VIOGPU3D_MAX_MEM_DESCS      12u

typedef struct _VIOGPU3D_MEM_RANGE
{
    PHYSICAL_ADDRESS Start;
    ULONG Length;
} VIOGPU3D_MEM_RANGE;

typedef struct _VIOGPU3D_CONTEXT
{
    PUCHAR BarVa[VIOGPU3D_MAX_BARS];
    SIZE_T BarLen[VIOGPU3D_MAX_BARS];
    PUCHAR CommonCfg;
    PUCHAR NotifyBase;
    PUCHAR DeviceCfg;
    ULONG ControlNotifyOff;
    PUCHAR DmaVa;
    PHYSICAL_ADDRESS DmaPhys;
    VIRTIO_VRING_DESC *VqDesc;
    VIRTIO_VRING_AVAIL *VqAvail;
    VIRTIO_VRING_USED *VqUsed;
    PUCHAR ReqBuf;
    PUCHAR RespBuf;
    USHORT VqSize;
    USHORT LastUsedIdx;
    KSPIN_LOCK VqLock;
    BOOLEAN HwReady;
    PHYSICAL_ADDRESS FrameBuffer;
    ULONGLONG FrameBufferLength;
    PVOID FrameBufferVa;
    ULONG PreferredWidth;
    ULONG PreferredHeight;
    ULONG Width;
    ULONG Height;
    ULONG Pitch;
    ULONG ScanoutResourceId;
    ULONG Context3dId;
    VIOGPU3D_CAPS Caps;
    VIOGPU3D_CAPS BridgeCaps;
    VIOGPU3D_UMD_BRIDGE Bridge;
    KSPIN_LOCK BridgeLock;
    BOOLEAN DisplayEnabled;
} VIOGPU3D_CONTEXT, *PVIOGPU3D_CONTEXT;

static const USHORT VioGpu3dStandardModes[][2] =
{
    { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1280, 800 },
    { 1366, 768 }, { 1440, 900 }, { 1600, 900 }, { 1920, 1080 },
    { 1920, 1200 }, { 2560, 1440 }, { 3840, 2160 },
};

static BOOLEAN
VioGpu3dModeFits(
    _In_ PVIOGPU3D_CONTEXT Context,
    _In_ ULONG Width,
    _In_ ULONG Height)
{
    ULONGLONG Required;

    if (Width == 0 || Height == 0 || Width > VIOGPU3D_MAX_WIDTH || Height > VIOGPU3D_MAX_HEIGHT)
        return FALSE;

    Required = (ULONGLONG)Width * SOFTGPU_DISPLAY_BYTES_PER_PIXEL * Height;
    return Required <= Context->FrameBufferLength;
}

static VOID
VioGpu3dAddMode(
    _Inout_ PSOFTGPU_PLATFORM_CONFIG Config,
    _In_ ULONG Width,
    _In_ ULONG Height)
{
    ULONG Index;

    if (Config->ModeCount >= RTL_NUMBER_OF(Config->Modes))
        return;

    for (Index = 0; Index < Config->ModeCount; Index++)
    {
        if (Config->Modes[Index].Width == Width && Config->Modes[Index].Height == Height)
            return;
    }

    Config->Modes[Config->ModeCount].Width = Width;
    Config->Modes[Config->ModeCount].Height = Height;
    Config->Modes[Config->ModeCount].Pitch = Width * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    Config->ModeCount++;
}

static BOOLEAN
VioGpu3dSubmitControlCmd(
    _Inout_ PVIOGPU3D_CONTEXT Context,
    _In_ const VOID *Req,
    _In_ ULONG ReqLen,
    _Out_writes_bytes_(RespLen) VOID *Resp,
    _In_ ULONG RespLen)
{
    KIRQL OldIrql;
    USHORT ExpectedUsed;
    USHORT AvailSlot;
    ULONG Poll;
    BOOLEAN Completed = FALSE;

    if (Context == NULL || !Context->HwReady || Req == NULL || Resp == NULL)
        return FALSE;
    if (ReqLen == 0 || ReqLen > VIOGPU3D_DMA_BUF_MAX || RespLen == 0 || RespLen > VIOGPU3D_DMA_BUF_MAX)
        return FALSE;

    KeAcquireSpinLock(&Context->VqLock, &OldIrql);

    RtlCopyMemory(Context->ReqBuf, Req, ReqLen);
    RtlZeroMemory(Context->RespBuf, RespLen);

    Context->VqDesc[0].Addr = (uint64_t)(Context->DmaPhys.QuadPart + VIOGPU3D_DMA_REQ_OFF);
    Context->VqDesc[0].Len = ReqLen;
    Context->VqDesc[0].Flags = VRING_DESC_F_NEXT;
    Context->VqDesc[0].Next = 1u;

    Context->VqDesc[1].Addr = (uint64_t)(Context->DmaPhys.QuadPart + VIOGPU3D_DMA_RESP_OFF);
    Context->VqDesc[1].Len = RespLen;
    Context->VqDesc[1].Flags = VRING_DESC_F_WRITE;
    Context->VqDesc[1].Next = 0u;

    ExpectedUsed = (USHORT)(Context->LastUsedIdx + 1u);
    AvailSlot = (USHORT)(Context->VqAvail->Idx & (Context->VqSize - 1u));
    Context->VqAvail->Ring[AvailSlot] = 0u;
    KeMemoryBarrier();
    Context->VqAvail->Idx++;
    KeMemoryBarrier();

    WRITE_REGISTER_USHORT((PUSHORT)(Context->NotifyBase + Context->ControlNotifyOff),
                          (USHORT)VIOGPU_QUEUE_CONTROL);

    for (Poll = 0; Poll < VIOGPU3D_POLL_LIMIT; ++Poll)
    {
        KeMemoryBarrier();
        if (*(volatile USHORT *)&Context->VqUsed->Idx != Context->LastUsedIdx)
        {
            Context->LastUsedIdx = ExpectedUsed;
            Completed = TRUE;
            break;
        }
        KeStallExecutionProcessor(10);
    }

    if (Completed)
        RtlCopyMemory(Resp, Context->RespBuf, RespLen);

    KeReleaseSpinLock(&Context->VqLock, OldIrql);
    return Completed;
}

static BOOLEAN
VioGpu3dMapCapBar(
    _Inout_ PVIOGPU3D_CONTEXT Context,
    _In_ const uint8_t *PciCfg,
    _In_ const VIOGPU3D_MEM_RANGE *Ranges,
    _In_ ULONG RangeCount,
    _In_ const VIRTIO_PCI_CAP_LOC *Cap,
    _Out_ PUCHAR *BaseOut)
{
    uint64_t BarPhys = 0;
    int Is64 = 0;
    ULONG NeededEnd;
    ULONG i;
    LONG Match = -1;

    *BaseOut = NULL;
    if (!Cap->Present || Cap->Bar >= VIOGPU3D_MAX_BARS || Cap->Length == 0)
        return FALSE;
    if ((ULONGLONG)Cap->Offset + Cap->Length > MAXULONG)
        return FALSE;
    NeededEnd = Cap->Offset + Cap->Length;

    if (Context->BarVa[Cap->Bar] == NULL)
    {
        if (VirtioPciReadBarAddress(PciCfg, 256u, Cap->Bar, &BarPhys, &Is64))
        {
            for (i = 0; i < RangeCount; ++i)
            {
                if ((uint64_t)Ranges[i].Start.QuadPart == BarPhys && Ranges[i].Length >= NeededEnd)
                {
                    Match = (LONG)i;
                    break;
                }
            }
        }
        if (Match < 0)
        {
            for (i = 0; i < RangeCount; ++i)
            {
                if (Ranges[i].Length >= NeededEnd)
                {
                    Match = (LONG)i;
                    break;
                }
            }
        }
        if (Match < 0)
            return FALSE;

        Context->BarVa[Cap->Bar] = MmMapIoSpace(Ranges[Match].Start, Ranges[Match].Length, MmNonCached);
        if (Context->BarVa[Cap->Bar] == NULL)
            return FALSE;
        Context->BarLen[Cap->Bar] = Ranges[Match].Length;
    }

    if (NeededEnd > Context->BarLen[Cap->Bar])
        return FALSE;

    *BaseOut = Context->BarVa[Cap->Bar];
    return TRUE;
}

static BOOLEAN
VioGpu3dInitVirtioPci(
    _Inout_ PVIOGPU3D_CONTEXT Context,
    _In_ PDXGK_INTERFACE DxgkInterface,
    _In_ const VIOGPU3D_MEM_RANGE *Ranges,
    _In_ ULONG RangeCount)
{
    uint8_t PciCfg[256];
    ULONG BytesRead = 0;
    VIRTIO_PCI_CAPS PciCaps;
    PUCHAR CommonBar = NULL;
    PUCHAR NotifyBar = NULL;
    PUCHAR DeviceBar = NULL;
    PHYSICAL_ADDRESS MaxPhys;
    ULONG HostFeatLo, HostFeatHi;
    ULONG GuestFeatLo, GuestFeatHi;
    UCHAR StatusByte;
    USHORT HwQueueSize;
    USHORT QueueNotifyOff;
    uint32_t NotifyOff = 0;
    uint64_t DescPa, AvailPa, UsedPa;
    ULONG NumScanouts = 1u;
    ULONG NumCapsets = 0u;
    USHORT PciCmd;
    ULONG BytesWritten = 0;
    VIRTIO_GPU_CTRL_HDR InfoReq;
    VIRTIO_GPU_RESP_DISPLAY_INFO InfoResp;
    uint32_t DispW = 0, DispH = 0;

    if (DxgkInterface->DxgkCbReadDeviceSpace == NULL || RangeCount == 0)
        return FALSE;

    RtlZeroMemory(PciCfg, sizeof(PciCfg));
    if (!NT_SUCCESS(DxgkInterface->DxgkCbReadDeviceSpace(DxgkInterface->DeviceHandle,
                                                         DXGK_WHICHSPACE_CONFIG,
                                                         PciCfg,
                                                         0,
                                                         sizeof(PciCfg),
                                                         &BytesRead)) ||
        BytesRead < 64u)
    {
        return FALSE;
    }

    PciCmd = (USHORT)((USHORT)PciCfg[0x04] | ((USHORT)PciCfg[0x05] << 8));
    if ((PciCmd & 0x06u) != 0x06u && DxgkInterface->DxgkCbWriteDeviceSpace != NULL)
    {
        PciCmd |= 0x06u;
        (VOID)DxgkInterface->DxgkCbWriteDeviceSpace(DxgkInterface->DeviceHandle,
                                                    DXGK_WHICHSPACE_CONFIG,
                                                    &PciCmd,
                                                    0x04,
                                                    sizeof(PciCmd),
                                                    &BytesWritten);
    }

    if (!VirtioPciParseConfigCaps(PciCfg, BytesRead, &PciCaps))
        return FALSE;
    if (PciCaps.CommonCfg.Length < VIRTIO_PCI_COMMON_MIN_LEN)
        return FALSE;

    if (!VioGpu3dMapCapBar(Context, PciCfg, Ranges, RangeCount, &PciCaps.CommonCfg, &CommonBar))
        return FALSE;
    if (!VioGpu3dMapCapBar(Context, PciCfg, Ranges, RangeCount, &PciCaps.NotifyCfg, &NotifyBar))
        return FALSE;

    Context->CommonCfg = CommonBar + PciCaps.CommonCfg.Offset;
    Context->NotifyBase = NotifyBar;
    if (PciCaps.DeviceCfg.Present &&
        VioGpu3dMapCapBar(Context, PciCfg, Ranges, RangeCount, &PciCaps.DeviceCfg, &DeviceBar))
    {
        Context->DeviceCfg = DeviceBar + PciCaps.DeviceCfg.Offset;
    }

    MaxPhys.QuadPart = MAXULONG64;
    Context->DmaVa = MmAllocateContiguousMemory((SIZE_T)VIOGPU3D_DMA_PAGES * PAGE_SIZE, MaxPhys);
    if (Context->DmaVa == NULL)
        return FALSE;
    RtlZeroMemory(Context->DmaVa, (SIZE_T)VIOGPU3D_DMA_PAGES * PAGE_SIZE);
    Context->DmaPhys = MmGetPhysicalAddress(Context->DmaVa);
    Context->VqDesc = (VIRTIO_VRING_DESC *)(Context->DmaVa + VIOGPU3D_DMA_DESC_OFF);
    Context->VqAvail = (VIRTIO_VRING_AVAIL *)(Context->DmaVa + VIOGPU3D_DMA_AVAIL_OFF);
    Context->VqUsed = (VIRTIO_VRING_USED *)(Context->DmaVa + VIOGPU3D_DMA_USED_OFF);
    Context->ReqBuf = Context->DmaVa + VIOGPU3D_DMA_REQ_OFF;
    Context->RespBuf = Context->DmaVa + VIOGPU3D_DMA_RESP_OFF;

    WRITE_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS, 0u);
    (VOID)READ_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS);

    StatusByte = VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER;
    WRITE_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS, StatusByte);

    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_DFSELECT), 0u);
    HostFeatLo = READ_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_DF));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_DFSELECT), 1u);
    HostFeatHi = READ_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_DF));

    if ((HostFeatHi & VIRTIO_F_VERSION_1_HI_BIT) == 0u)
        return FALSE;

    GuestFeatLo = HostFeatLo & (ULONG)(VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_EDID |
                                       VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT);
    GuestFeatHi = VIRTIO_F_VERSION_1_HI_BIT;

    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_GFSELECT), 0u);
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_GF), GuestFeatLo);
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_GFSELECT), 1u);
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_GF), GuestFeatHi);

    StatusByte |= VIRTIO_STATUS_FEATURES_OK;
    WRITE_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS, StatusByte);
    if ((READ_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS) & VIRTIO_STATUS_FEATURES_OK) == 0u)
        return FALSE;

    WRITE_REGISTER_USHORT((PUSHORT)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_SELECT), (USHORT)VIOGPU_QUEUE_CONTROL);
    HwQueueSize = READ_REGISTER_USHORT((PUSHORT)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_SIZE));
    if (HwQueueSize < 2u)
        return FALSE;
    Context->VqSize = (HwQueueSize > VIOGPU_RING_SIZE) ? (USHORT)VIOGPU_RING_SIZE : HwQueueSize;
    WRITE_REGISTER_USHORT((PUSHORT)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_SIZE), Context->VqSize);

    QueueNotifyOff = READ_REGISTER_USHORT((PUSHORT)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_NOFF));
    if (!VirtioVqComputeNotifyOffset(&PciCaps, QueueNotifyOff, &NotifyOff))
        return FALSE;
    if ((SIZE_T)NotifyOff + sizeof(USHORT) > Context->BarLen[PciCaps.NotifyCfg.Bar])
        return FALSE;
    Context->ControlNotifyOff = NotifyOff;

    DescPa = (uint64_t)(Context->DmaPhys.QuadPart + VIOGPU3D_DMA_DESC_OFF);
    AvailPa = (uint64_t)(Context->DmaPhys.QuadPart + VIOGPU3D_DMA_AVAIL_OFF);
    UsedPa = (uint64_t)(Context->DmaPhys.QuadPart + VIOGPU3D_DMA_USED_OFF);

    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_DESCLO), (ULONG)(DescPa & 0xFFFFFFFFULL));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_DESCHI), (ULONG)(DescPa >> 32));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_AVAILLO), (ULONG)(AvailPa & 0xFFFFFFFFULL));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_AVAILHI), (ULONG)(AvailPa >> 32));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_USEDLO), (ULONG)(UsedPa & 0xFFFFFFFFULL));
    WRITE_REGISTER_ULONG((PULONG)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_USEDHI), (ULONG)(UsedPa >> 32));
    WRITE_REGISTER_USHORT((PUSHORT)(Context->CommonCfg + VIRTIO_PCI_COMMON_Q_ENABLE), 1u);

    StatusByte |= VIRTIO_STATUS_DRIVER_OK;
    WRITE_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS, StatusByte);

    if (Context->DeviceCfg != NULL && PciCaps.DeviceCfg.Length >= 16u)
    {
        NumScanouts = READ_REGISTER_ULONG((PULONG)(Context->DeviceCfg + VIRTIO_GPU_DEVCFG_NUM_SCANOUTS));
        NumCapsets = READ_REGISTER_ULONG((PULONG)(Context->DeviceCfg + VIRTIO_GPU_DEVCFG_NUM_CAPSETS));
        if (NumScanouts == 0u)
            NumScanouts = 1u;
    }

    VioGpu3dCapsInit(&Context->Caps, (uint64_t)GuestFeatLo, NumScanouts, NumCapsets);
    Context->LastUsedIdx = 0u;
    Context->HwReady = TRUE;

    if (VioGpu3dBuildGetDisplayInfo(&InfoReq) &&
        VioGpu3dSubmitControlCmd(Context, &InfoReq, sizeof(InfoReq), &InfoResp, sizeof(InfoResp)) &&
        VioGpu3dExtractDisplayMode(&InfoResp, VIOGPU3D_SCANOUT_ID, &DispW, &DispH))
    {
        Context->PreferredWidth = DispW;
        Context->PreferredHeight = DispH;
    }

    return TRUE;
}

static NTSTATUS
VioGpu3dConfigureScanout(
    _Inout_ PVIOGPU3D_CONTEXT Context,
    _In_ ULONG Width,
    _In_ ULONG Height)
{
    VIRTIO_GPU_RESOURCE_CREATE_2D CreateCmd;
    VIRTIO_GPU_ATTACH_BACKING_SINGLE AttachCmd;
    VIRTIO_GPU_SET_SCANOUT ScanoutCmd;
    VIRTIO_GPU_TRANSFER_TO_HOST_2D TransferCmd;
    VIRTIO_GPU_RESOURCE_FLUSH FlushCmd;
    VIRTIO_GPU_RESOURCE_UNREF UnrefCmd;
    VIRTIO_GPU_CTRL_HDR Resp;
    ULONG ResourceId;
    ULONG SurfaceBytes;

    if (!VioGpu3dModeFits(Context, Width, Height))
        return STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_SOURCE_MODE;

    SurfaceBytes = Width * Height * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    ResourceId = VioGpu3dAllocResourceId(&Context->Caps);
    if (!VioGpu3dBuildCreate2D(&CreateCmd,
                               ResourceId,
                               VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM,
                               Width,
                               Height))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!VioGpu3dBuildAttachBackingSingle(&AttachCmd,
                                          ResourceId,
                                          (uint64_t)Context->FrameBuffer.QuadPart,
                                          SurfaceBytes))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!VioGpu3dBuildSetScanout(&ScanoutCmd,
                                 VIOGPU3D_SCANOUT_ID,
                                 ResourceId,
                                 0,
                                 0,
                                 Width,
                                 Height))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Context->HwReady)
    {
        if (Context->ScanoutResourceId != 0)
        {
            VIRTIO_GPU_SET_SCANOUT DetachCmd;
            RtlZeroMemory(&DetachCmd, sizeof(DetachCmd));
            DetachCmd.Hdr.Type = VIRTIO_GPU_CMD_SET_SCANOUT;
            DetachCmd.ScanoutId = VIOGPU3D_SCANOUT_ID;
            DetachCmd.ResourceId = 0u;
            (VOID)VioGpu3dSubmitControlCmd(Context, &DetachCmd, sizeof(DetachCmd), &Resp, sizeof(Resp));
            if (VioGpu3dBuildResourceUnref(&UnrefCmd, Context->ScanoutResourceId))
                (VOID)VioGpu3dSubmitControlCmd(Context, &UnrefCmd, sizeof(UnrefCmd), &Resp, sizeof(Resp));
        }

        if (!VioGpu3dSubmitControlCmd(Context, &CreateCmd, sizeof(CreateCmd), &Resp, sizeof(Resp)) ||
            !VioGpu3dValidateResponse(&Resp, VIRTIO_GPU_RESP_OK_NODATA))
        {
            return STATUS_IO_DEVICE_ERROR;
        }
        if (!VioGpu3dSubmitControlCmd(Context, &AttachCmd, sizeof(AttachCmd), &Resp, sizeof(Resp)) ||
            !VioGpu3dValidateResponse(&Resp, VIRTIO_GPU_RESP_OK_NODATA))
        {
            return STATUS_IO_DEVICE_ERROR;
        }
        if (!VioGpu3dSubmitControlCmd(Context, &ScanoutCmd, sizeof(ScanoutCmd), &Resp, sizeof(Resp)) ||
            !VioGpu3dValidateResponse(&Resp, VIRTIO_GPU_RESP_OK_NODATA))
        {
            return STATUS_IO_DEVICE_ERROR;
        }
    }

    Context->ScanoutResourceId = ResourceId;
    Context->Width = Width;
    Context->Height = Height;
    Context->Pitch = Width * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    Context->DisplayEnabled = TRUE;

    if (Context->HwReady &&
        VioGpu3dBuildTransfer2D(&TransferCmd, ResourceId, Width, Height, Context->Pitch,
                                SOFTGPU_DISPLAY_BYTES_PER_PIXEL, 0, 0, Width, Height) &&
        VioGpu3dBuildFlush(&FlushCmd, ResourceId, Width, Height, 0, 0, Width, Height))
    {
        (VOID)VioGpu3dSubmitControlCmd(Context, &TransferCmd, sizeof(TransferCmd), &Resp, sizeof(Resp));
        (VOID)VioGpu3dSubmitControlCmd(Context, &FlushCmd, sizeof(FlushCmd), &Resp, sizeof(Resp));
    }

    return STATUS_SUCCESS;
}

static NTSTATUS
VioGpu3dSetMode(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ const SOFTGPU_DISPLAY_MODE *Mode)
{
    PAGED_CODE();

    if (Device == NULL || Device->PlatformContext == NULL || Mode == NULL)
        return STATUS_INVALID_PARAMETER;

    return VioGpu3dConfigureScanout(Device->PlatformContext, Mode->Width, Mode->Height);
}

static VOID
VioGpu3dRelease(
    _In_ PVIOGPU3D_CONTEXT Context)
{
    ULONG i;

    if (Context == NULL)
        return;

    if (Context->HwReady && Context->CommonCfg != NULL)
    {
        WRITE_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS, 0u);
        (VOID)READ_REGISTER_UCHAR(Context->CommonCfg + VIRTIO_PCI_COMMON_STATUS);
        Context->HwReady = FALSE;
    }

    if (Context->DmaVa != NULL)
        MmFreeContiguousMemory(Context->DmaVa);
    if (Context->FrameBufferVa != NULL)
        MmFreeContiguousMemory(Context->FrameBufferVa);
    for (i = 0; i < VIOGPU3D_MAX_BARS; ++i)
    {
        if (Context->BarVa[i] != NULL)
            MmUnmapIoSpace(Context->BarVa[i], Context->BarLen[i]);
    }
    ExFreePoolWithTag(Context, VIOGPU3D_TAG);
}

static NTSTATUS
VioGpu3dOpen(
    _In_ PDXGK_INTERFACE DxgkInterface,
    _Out_ PVIOGPU3D_CONTEXT *Opened)
{
    DXGK_DEVICE_INFO DeviceInfo;
    PCM_FULL_RESOURCE_DESCRIPTOR Full;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Desc;
    VIOGPU3D_MEM_RANGE Ranges[VIOGPU3D_MAX_MEM_DESCS];
    ULONG RangeCount = 0;
    PHYSICAL_ADDRESS MaxPhys;
    PVIOGPU3D_CONTEXT Context;
    ULONG FullIndex;
    ULONG Index;
    SIZE_T BackingBytes;
    VIRTIO_GPU_CTX_CREATE CtxCmd;
    VIRTIO_GPU_CTRL_HDR Resp;

    *Opened = NULL;
    Context = ExAllocatePoolZero(NonPagedPool, sizeof(*Context), VIOGPU3D_TAG);
    if (Context == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    KeInitializeSpinLock(&Context->VqLock);
    KeInitializeSpinLock(&Context->BridgeLock);

    RtlZeroMemory(&DeviceInfo, sizeof(DeviceInfo));
    if (DxgkInterface->DxgkCbGetDeviceInformation != NULL &&
        NT_SUCCESS(DxgkInterface->DxgkCbGetDeviceInformation(DxgkInterface->DeviceHandle, &DeviceInfo)) &&
        DeviceInfo.TranslatedResourceList != NULL)
    {
        Full = DeviceInfo.TranslatedResourceList->List;
        for (FullIndex = 0; FullIndex < DeviceInfo.TranslatedResourceList->Count; FullIndex++)
        {
            for (Index = 0; Index < Full->PartialResourceList.Count; Index++)
            {
                Desc = &Full->PartialResourceList.PartialDescriptors[Index];
                if (Desc->Type == CmResourceTypeMemory &&
                    Desc->u.Memory.Length >= PAGE_SIZE &&
                    RangeCount < VIOGPU3D_MAX_MEM_DESCS)
                {
                    Ranges[RangeCount].Start = Desc->u.Memory.Start;
                    Ranges[RangeCount].Length = Desc->u.Memory.Length;
                    RangeCount++;
                }
            }
            Full = (PCM_FULL_RESOURCE_DESCRIPTOR)&Full->PartialResourceList.PartialDescriptors[Full->PartialResourceList.Count];
        }
    }

    BackingBytes = (SIZE_T)1920 * 1200 * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    MaxPhys.QuadPart = MAXULONG64;
    Context->FrameBufferVa = MmAllocateContiguousMemory(BackingBytes, MaxPhys);
    if (Context->FrameBufferVa == NULL)
    {
        BackingBytes = (SIZE_T)VIOGPU3D_DEFAULT_WIDTH * VIOGPU3D_DEFAULT_HEIGHT * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
        Context->FrameBufferVa = MmAllocateContiguousMemory(BackingBytes, MaxPhys);
        if (Context->FrameBufferVa == NULL)
        {
            VioGpu3dRelease(Context);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
    }

    RtlZeroMemory(Context->FrameBufferVa, BackingBytes);
    Context->FrameBuffer = MmGetPhysicalAddress(Context->FrameBufferVa);
    Context->FrameBufferLength = BackingBytes;

    if (!VioGpu3dInitVirtioPci(Context, DxgkInterface, Ranges, RangeCount))
    {
        VioGpu3dCapsInit(&Context->Caps,
                         VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_EDID | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                         1u,
                         2u);
    }

    VioGpu3dCapsInit(&Context->BridgeCaps,
                     Context->Caps.NegotiatedFeatures | VIRTIO_GPU_F_VIRGL |
                     VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     Context->Caps.NumScanouts ? Context->Caps.NumScanouts : 1u,
                     Context->Caps.NumCapsets ? Context->Caps.NumCapsets : 2u);
    VioGpu3dBridgeInit(&Context->Bridge, &Context->BridgeCaps);
    Context->Context3dId = VioGpu3dAllocContextId(&Context->Caps);
    if (Context->HwReady && Context->Caps.HasVirgl &&
        VioGpu3dBuildCtxCreate(&CtxCmd, Context->Context3dId, VIRTIO_GPU_CAPSET_VIRGL2, "LiberNT-WDDM32"))
    {
        (VOID)VioGpu3dSubmitControlCmd(Context, &CtxCmd, sizeof(CtxCmd), &Resp, sizeof(Resp));
    }

    DPRINT1("VIOGPU3D: hw=%u backing %I64u KB at 0x%I64x (features 0x%I64x, capsets %u, disp %lux%lu, ctx %lu)\n",
            (unsigned)Context->HwReady,
            Context->FrameBufferLength / 1024,
            Context->FrameBuffer.QuadPart,
            Context->Caps.NegotiatedFeatures,
            Context->Caps.NumCapsets,
            Context->PreferredWidth,
            Context->PreferredHeight,
            Context->Context3dId);

    *Opened = Context;
    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformValidatePdo(
    _In_ PDEVICE_OBJECT PhysicalDeviceObject)
{
    return PhysicalDeviceObject != NULL ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
}

NTSTATUS
SoftGpuPlatformQueryStart(
    _In_ PSOFTGPU_DEVICE Device,
    _In_ PDXGK_INTERFACE DxgkInterface,
    _Out_ PSOFTGPU_PLATFORM_CONFIG Config)
{
    PVIOGPU3D_CONTEXT Context;
    SIZE_T SlabSize;
    ULONG PreferredWidth;
    ULONG PreferredHeight;
    ULONG Index;
    NTSTATUS Status;

    PAGED_CODE();

    if (Device == NULL || DxgkInterface == NULL || Config == NULL)
        return STATUS_INVALID_PARAMETER;

    RtlZeroMemory(Config, sizeof(*Config));
    Context = Device->PlatformContext;
    if (Context == NULL)
    {
        Status = VioGpu3dOpen(DxgkInterface, &Context);
        if (!NT_SUCCESS(Status))
            return Status;
        Device->PlatformContext = Context;
    }

    PreferredWidth = (Context->PreferredWidth != 0 && VioGpu3dModeFits(Context, Context->PreferredWidth, Context->PreferredHeight))
        ? Context->PreferredWidth : VIOGPU3D_DEFAULT_WIDTH;
    PreferredHeight = (Context->PreferredHeight != 0 && VioGpu3dModeFits(Context, Context->PreferredWidth, Context->PreferredHeight))
        ? Context->PreferredHeight : VIOGPU3D_DEFAULT_HEIGHT;
    if (!VioGpu3dModeFits(Context, PreferredWidth, PreferredHeight))
        return STATUS_DEVICE_CONFIGURATION_ERROR;

    VioGpu3dAddMode(Config, PreferredWidth, PreferredHeight);
    for (Index = 0; Index < RTL_NUMBER_OF(VioGpu3dStandardModes); Index++)
    {
        if (VioGpu3dModeFits(Context, VioGpu3dStandardModes[Index][0], VioGpu3dStandardModes[Index][1]))
            VioGpu3dAddMode(Config, VioGpu3dStandardModes[Index][0], VioGpu3dStandardModes[Index][1]);
    }

    Status = VioGpu3dConfigureScanout(Context, PreferredWidth, PreferredHeight);
    if (!NT_SUCCESS(Status))
        return Status;

    Config->Width = PreferredWidth;
    Config->Height = PreferredHeight;
    Config->Format = D3DDDIFMT_X8R8G8B8;
    Config->ScanoutPhysicalAddress = Context->FrameBuffer;
    Config->ScanoutPitch = PreferredWidth * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    Config->ScanoutSize = Context->FrameBufferLength;
    Config->CurrentMode = 0;
    Config->SetMode = VioGpu3dSetMode;

    for (Index = 0; Index < Config->ModeCount; Index++)
    {
        Status = SoftGpu2dComputeAllocationSlabSize(Config->Modes[Index].Width,
                                                    Config->Modes[Index].Height,
                                                    SOFTGPU_2D_WORKING_SURFACE_COUNT,
                                                    MAXULONG_PTR,
                                                    &SlabSize);
        if (!NT_SUCCESS(Status))
            return Status;
        Config->Modes[Index].AllocationSlabSize = min(SlabSize, SOFTGPU_MAX_ALLOCATION_SLAB_SIZE);
    }
    Config->MinimumAllocationSlabSize = Config->Modes[0].AllocationSlabSize;
    return STATUS_SUCCESS;
}

ULONG
SoftGpuPlatformDmaBufferPrivateDataSize(VOID)
{
    return 0;
}

ULONG
SoftGpuPlatformDmaBufferSegmentSet(VOID)
{
    return 0;
}

NTSTATUS
SoftGpuPlatformStartScanout(
    _Inout_ PSOFTGPU_DEVICE Device)
{
    if (Device == NULL || Device->PlatformContext == NULL)
        return STATUS_INVALID_PARAMETER;
    ((PVIOGPU3D_CONTEXT)Device->PlatformContext)->DisplayEnabled = TRUE;
    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformStopScanout(
    _Inout_ PSOFTGPU_DEVICE Device)
{
    if (Device == NULL || Device->PlatformContext == NULL)
        return STATUS_SUCCESS;
    VioGpu3dRelease(Device->PlatformContext);
    Device->PlatformContext = NULL;
    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformSetPrimary(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ PHYSICAL_ADDRESS PrimaryAddress,
    _In_ ULONG Pitch,
    _In_ ULONG Width,
    _In_ ULONG Height,
    _In_ BOOLEAN Visible)
{
    PVIOGPU3D_CONTEXT Context;

    UNREFERENCED_PARAMETER(PrimaryAddress);
    UNREFERENCED_PARAMETER(Pitch);

    if (Device == NULL || Device->PlatformContext == NULL)
        return STATUS_INVALID_PARAMETER;

    Context = Device->PlatformContext;
    Context->DisplayEnabled = Visible;
    if (!Visible)
        return STATUS_SUCCESS;

    if (Width != Context->Width || Height != Context->Height)
        return VioGpu3dConfigureScanout(Context, Width, Height);

    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformPresentDisplayOnly(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ const DXGKARG_PRESENT_DISPLAYONLY *PresentDisplayOnly)
{
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(PresentDisplayOnly);
    return STATUS_NOT_SUPPORTED;
}

NTSTATUS
SoftGpuPlatformUpdatePointer(
    _Inout_ PSOFTGPU_DEVICE Device)
{
    UNREFERENCED_PARAMETER(Device);
    return STATUS_NOT_SUPPORTED;
}

VOID
SoftGpuPlatformScanoutWritten(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ const RECT *Rect)
{
    PVIOGPU3D_CONTEXT Context;
    VIRTIO_GPU_TRANSFER_TO_HOST_2D TransferCmd;
    VIRTIO_GPU_RESOURCE_FLUSH FlushCmd;
    VIRTIO_GPU_CTRL_HDR Resp;
    ULONG X, Y, W, H;

    if (Device == NULL || Device->PlatformContext == NULL || Rect == NULL)
        return;

    Context = Device->PlatformContext;
    if (!Context->DisplayEnabled || Context->ScanoutResourceId == 0)
        return;
    if (Rect->right <= Rect->left || Rect->bottom <= Rect->top)
        return;

    X = (Rect->left < 0) ? 0u : (ULONG)Rect->left;
    Y = (Rect->top < 0) ? 0u : (ULONG)Rect->top;
    W = (ULONG)(Rect->right - (LONG)X);
    H = (ULONG)(Rect->bottom - (LONG)Y);

    if (VioGpu3dBuildTransfer2D(&TransferCmd,
                                Context->ScanoutResourceId,
                                Context->Width,
                                Context->Height,
                                Context->Pitch,
                                SOFTGPU_DISPLAY_BYTES_PER_PIXEL,
                                X, Y, W, H) &&
        VioGpu3dBuildFlush(&FlushCmd,
                           Context->ScanoutResourceId,
                           Context->Width,
                           Context->Height,
                           X, Y, W, H))
    {
        if (Context->HwReady)
        {
            (VOID)VioGpu3dSubmitControlCmd(Context, &TransferCmd, sizeof(TransferCmd), &Resp, sizeof(Resp));
            (VOID)VioGpu3dSubmitControlCmd(Context, &FlushCmd, sizeof(FlushCmd), &Resp, sizeof(Resp));
        }
    }
}

VOID
SoftGpuPlatformFillNodeMetadata(
    _In_ ULONG NodeOrdinal,
    _Out_ DXGKARG_GETNODEMETADATA *GetNodeMetadata)
{
    static const WCHAR FriendlyName[] = L"VirtIO-GPU 3D";

    UNREFERENCED_PARAMETER(NodeOrdinal);
    GetNodeMetadata->EngineType = DXGK_ENGINE_TYPE_3D;
    RtlCopyMemory(GetNodeMetadata->FriendlyName, FriendlyName, sizeof(FriendlyName));
}

VOID
SoftGpuPlatformInitializeTiming(
    _Inout_ PSOFTGPU_DEVICE Device)
{
    if (Device != NULL)
        InterlockedExchange(&Device->ScanoutVBlankAvailable, 0);
}

BOOLEAN
SoftGpuPlatformWaitForVerticalBlank(
    _Inout_ PSOFTGPU_DEVICE Device)
{
    UNREFERENCED_PARAMETER(Device);
    return FALSE;
}

NTSTATUS
SoftGpuPlatformQueryScanLine(
    _In_ PSOFTGPU_DEVICE Device,
    _Inout_ PDXGKARG_GETSCANLINE GetScanLine)
{
    if (Device == NULL || GetScanLine == NULL || GetScanLine->VidPnTargetId != 0)
        return STATUS_INVALID_PARAMETER;
    return STATUS_NOT_SUPPORTED;
}

MEMORY_CACHING_TYPE
SoftGpuPlatformSegmentCacheType(VOID)
{
    return MmCached;
}

NTSTATUS
SoftGpuPlatformSetDisplayPower(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ BOOLEAN On)
{
    if (Device == NULL || Device->PlatformContext == NULL)
        return STATUS_NOT_SUPPORTED;

    ((PVIOGPU3D_CONTEXT)Device->PlatformContext)->DisplayEnabled = On;
    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformQueryDescriptor(
    _In_ PSOFTGPU_DEVICE Device,
    _Inout_ PDXGK_DEVICE_DESCRIPTOR DeviceDescriptor)
{
    ULONG Length;

    if (Device->EdidLength == 0)
        return STATUS_MONITOR_NO_DESCRIPTOR;
    if (DeviceDescriptor->DescriptorOffset >= Device->EdidLength)
        return STATUS_MONITOR_NO_MORE_DESCRIPTOR_DATA;
    if (DeviceDescriptor->DescriptorBuffer == NULL)
        return STATUS_INVALID_PARAMETER;

    Length = min(DeviceDescriptor->DescriptorLength, Device->EdidLength - DeviceDescriptor->DescriptorOffset);
    RtlCopyMemory(DeviceDescriptor->DescriptorBuffer, Device->Edid + DeviceDescriptor->DescriptorOffset, Length);
    DeviceDescriptor->DescriptorLength = Length;
    return STATUS_SUCCESS;
}

NTSTATUS
SoftGpuPlatformEscape(
    _Inout_ PSOFTGPU_DEVICE Device,
    _In_ CONST DXGKARG_ESCAPE *Escape)
{
    PVIOGPU3D_CONTEXT Context;
    KIRQL OldIrql;
    VIRTIO_GPU_CTX_CREATE CtxCmd;
    VIRTIO_GPU_CMD_SUBMIT SubmitCmd;
    VIRTIO_GPU_CTRL_HDR Resp;
    uint32_t GpuCmdType = 0;
    int Result;

    if (Device == NULL || Device->PlatformContext == NULL ||
        Escape == NULL || Escape->pPrivateDriverData == NULL)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Escape->PrivateDriverDataSize < sizeof(VIOGPU3D_ESCAPE_HDR))
        return STATUS_NOT_SUPPORTED;

    Context = Device->PlatformContext;
    RtlZeroMemory(&CtxCmd, sizeof(CtxCmd));
    RtlZeroMemory(&SubmitCmd, sizeof(SubmitCmd));

    KeAcquireSpinLock(&Context->BridgeLock, &OldIrql);
    Result = VioGpu3dBridgeDispatchEscape(&Context->Bridge,
                                          Escape->pPrivateDriverData,
                                          Escape->PrivateDriverDataSize,
                                          &CtxCmd,
                                          &SubmitCmd,
                                          &GpuCmdType);
    if (Result == 1 && GpuCmdType == VIRTIO_GPU_CMD_SUBMIT_3D && SubmitCmd.Hdr.FenceId != 0ULL)
        VioGpu3dBridgeSignalFence(&Context->Bridge, SubmitCmd.Hdr.FenceId);
    KeReleaseSpinLock(&Context->BridgeLock, OldIrql);

    if (Result < 0)
        return STATUS_NOT_SUPPORTED;
    if (Result == 0)
        return STATUS_INVALID_PARAMETER;

    if (Context->HwReady && Context->Caps.HasVirgl)
    {
        if (GpuCmdType == VIRTIO_GPU_CMD_CTX_CREATE)
            (VOID)VioGpu3dSubmitControlCmd(Context, &CtxCmd, sizeof(CtxCmd), &Resp, sizeof(Resp));
        else if (GpuCmdType == VIRTIO_GPU_CMD_SUBMIT_3D)
            (VOID)VioGpu3dSubmitControlCmd(Context, &SubmitCmd, sizeof(SubmitCmd), &Resp, sizeof(Resp));
    }

    return STATUS_SUCCESS;
}
