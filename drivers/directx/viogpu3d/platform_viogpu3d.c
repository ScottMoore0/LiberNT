/*
 * PROJECT:     LiberNT VirtIO-GPU WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-GPU 1.2 (2D + VirGL/Venus 3D) platform provider for the WDDM engine
 */

#include "softgpu.h"
#include "softgpu_2d_core.h"
#include "viogpu3d_proto.h"
#include "virtio_pci.h"

#define VIOGPU3D_TAG                '3GoV'
#define VIOGPU3D_DEFAULT_WIDTH      1280u
#define VIOGPU3D_DEFAULT_HEIGHT     720u
#define VIOGPU3D_MAX_WIDTH          3840u
#define VIOGPU3D_MAX_HEIGHT         2160u
#define VIOGPU3D_SCANOUT_ID         0u

typedef struct _VIOGPU3D_CONTEXT
{
    PUCHAR MmioBase;
    SIZE_T MmioLength;
    PHYSICAL_ADDRESS FrameBuffer;
    ULONGLONG FrameBufferLength;
    PVOID FrameBufferVa;
    ULONG Width;
    ULONG Height;
    ULONG Pitch;
    ULONG ScanoutResourceId;
    ULONG Context3dId;
    VIOGPU3D_CAPS Caps;
    VIOGPU_SPLIT_VQ ControlVq;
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

static NTSTATUS
VioGpu3dConfigureScanout(
    _Inout_ PVIOGPU3D_CONTEXT Context,
    _In_ ULONG Width,
    _In_ ULONG Height)
{
    VIRTIO_GPU_RESOURCE_CREATE_2D CreateCmd;
    VIRTIO_GPU_SET_SCANOUT ScanoutCmd;
    ULONG ResourceId;

    if (!VioGpu3dModeFits(Context, Width, Height))
        return STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_SOURCE_MODE;

    ResourceId = VioGpu3dAllocResourceId(&Context->Caps);
    if (!VioGpu3dBuildCreate2D(&CreateCmd,
                               ResourceId,
                               VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM,
                               Width,
                               Height))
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

    Context->ScanoutResourceId = ResourceId;
    Context->Width = Width;
    Context->Height = Height;
    Context->Pitch = Width * SOFTGPU_DISPLAY_BYTES_PER_PIXEL;
    Context->DisplayEnabled = TRUE;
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
    if (Context == NULL)
        return;

    if (Context->FrameBufferVa != NULL)
        MmFreeContiguousMemory(Context->FrameBufferVa);
    if (Context->MmioBase != NULL)
        MmUnmapIoSpace(Context->MmioBase, Context->MmioLength);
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
    PHYSICAL_ADDRESS MmioPhys;
    PHYSICAL_ADDRESS MaxPhys;
    PVIOGPU3D_CONTEXT Context;
    ULONG FullIndex;
    ULONG Index;
    SIZE_T BackingBytes;
    VIRTIO_GPU_CTX_CREATE CtxCmd;

    *Opened = NULL;
    Context = ExAllocatePoolZero(NonPagedPool, sizeof(*Context), VIOGPU3D_TAG);
    if (Context == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    MmioPhys.QuadPart = 0;
    RtlZeroMemory(&DeviceInfo, sizeof(DeviceInfo));
    if (DxgkInterface->DxgkCbGetDeviceInformation != NULL &&
        NT_SUCCESS(DxgkInterface->DxgkCbGetDeviceInformation(DxgkInterface->DeviceHandle, &DeviceInfo)) &&
        DeviceInfo.TranslatedResourceList != NULL)
    {
        for (FullIndex = 0; FullIndex < DeviceInfo.TranslatedResourceList->Count; FullIndex++)
        {
            Full = &DeviceInfo.TranslatedResourceList->List[FullIndex];
            for (Index = 0; Index < Full->PartialResourceList.Count; Index++)
            {
                Desc = &Full->PartialResourceList.PartialDescriptors[Index];
                if (Desc->Type == CmResourceTypeMemory && MmioPhys.QuadPart == 0 && Desc->u.Memory.Length >= PAGE_SIZE)
                {
                    MmioPhys = Desc->u.Memory.Start;
                    Context->MmioLength = Desc->u.Memory.Length;
                }
            }
        }
    }

    if (MmioPhys.QuadPart != 0)
    {
        Context->MmioBase = MmMapIoSpace(MmioPhys, Context->MmioLength, MmNonCached);
        if (Context->MmioBase == NULL)
        {
            VioGpu3dRelease(Context);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
    }

    /* Allocate a contiguous backing store for guest-resident 2D/3D scanouts */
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

    (VOID)VirtioVqInit(&Context->ControlVq, VIOGPU_RING_SIZE);
    VioGpu3dCapsInit(&Context->Caps,
                     VIRTIO_GPU_F_VIRGL | VIRTIO_GPU_F_EDID | VIRTIO_GPU_F_RESOURCE_BLOB | VIRTIO_GPU_F_CONTEXT_INIT,
                     1u,
                     2u);

    Context->Context3dId = VioGpu3dAllocContextId(&Context->Caps);
    (VOID)VioGpu3dBuildCtxCreate(&CtxCmd,
                                 Context->Context3dId,
                                 VIRTIO_GPU_CAPSET_VIRGL2,
                                 "LiberNT-WDDM32");

    DPRINT1("VIOGPU3D: initialized backing %I64u KB at 0x%I64x (features 0x%I64x, ctx %lu)\n",
            Context->FrameBufferLength / 1024,
            Context->FrameBuffer.QuadPart,
            Context->Caps.NegotiatedFeatures,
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

    PreferredWidth = VIOGPU3D_DEFAULT_WIDTH;
    PreferredHeight = VIOGPU3D_DEFAULT_HEIGHT;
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
                                X, Y, W, H))
    {
        (VOID)VioGpu3dBuildFlush(&FlushCmd,
                                 Context->ScanoutResourceId,
                                 Context->Width,
                                 Context->Height,
                                 X, Y, W, H);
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
