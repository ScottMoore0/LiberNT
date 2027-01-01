/*
 * PROJECT:     LiberNT Windows Hypervisor Platform API (WinHvPlatform.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Standard WHv* user-mode hypervisor API backed by \\.\LntVmm
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <winioctl.h>
#include <string.h>
#include <WinHvPlatform.h>
#include <libernt/drivers/lntvmm.h>

typedef struct _WHV_PARTITION_CTX
{
    HANDLE Device;
    uint32_t PartitionId;
    uint32_t ProcessorCount;
    uint64_t ExtendedVmExits;
} WHV_PARTITION_CTX;

static HANDLE OpenLntVmmDevice(void)
{
    return CreateFileW(L"\\\\.\\LntVmm", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

HRESULT WINAPI WHvGetCapability(WHV_CAPABILITY_CODE CapabilityCode, VOID *CapabilityBuffer,
                                UINT32 CapabilityBufferSizeInBytes, UINT32 *WrittenSizeInBytes)
{
    HANDLE Dev;
    LNTVMM_CAPABILITY Cap;
    DWORD Ret = 0;

    if (!CapabilityBuffer)
        return E_INVALIDARG;
    if (WrittenSizeInBytes)
        *WrittenSizeInBytes = 0;
    memset(&Cap, 0, sizeof(Cap));

    Dev = OpenLntVmmDevice();
    if (Dev != INVALID_HANDLE_VALUE)
    {
        DeviceIoControl(Dev, IOCTL_LNTVMM_GET_CAPABILITY, NULL, 0, &Cap, sizeof(Cap), &Ret, NULL);
        CloseHandle(Dev);
    }

    switch (CapabilityCode)
    {
        case WHvCapabilityCodeHypervisorPresent:
            if (CapabilityBufferSizeInBytes < sizeof(BOOL))
                return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            *(BOOL *)CapabilityBuffer = Cap.HypervisorPresent ? TRUE : FALSE;
            if (WrittenSizeInBytes) *WrittenSizeInBytes = sizeof(BOOL);
            return S_OK;

        case WHvCapabilityCodeFeatures:
        case WHvCapabilityCodeExtendedVmExits:
            if (CapabilityBufferSizeInBytes < sizeof(UINT64))
                return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            *(UINT64 *)CapabilityBuffer = Cap.Features;
            if (WrittenSizeInBytes) *WrittenSizeInBytes = sizeof(UINT64);
            return S_OK;

        case WHvCapabilityCodeProcessorVendor:
            if (CapabilityBufferSizeInBytes < sizeof(UINT32))
                return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            *(UINT32 *)CapabilityBuffer = (Cap.BackendType == LNTVMM_BACKEND_AMD_SVM) ? 0 : 1;
            if (WrittenSizeInBytes) *WrittenSizeInBytes = sizeof(UINT32);
            return S_OK;

        default:
            return E_INVALIDARG;
    }
}

HRESULT WINAPI WHvCreatePartition(WHV_PARTITION_HANDLE *Partition)
{
    HANDLE Dev;
    LNTVMM_PARTITION_REQ Req;
    DWORD Ret = 0;
    WHV_PARTITION_CTX *Ctx;

    if (!Partition)
        return E_INVALIDARG;
    *Partition = NULL;

    Dev = OpenLntVmmDevice();
    if (Dev == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32(GetLastError());

    memset(&Req, 0, sizeof(Req));
    if (!DeviceIoControl(Dev, IOCTL_LNTVMM_CREATE_PARTITION, NULL, 0, &Req, sizeof(Req), &Ret, NULL))
    {
        DWORD Err = GetLastError();
        CloseHandle(Dev);
        return HRESULT_FROM_WIN32(Err);
    }

    Ctx = (WHV_PARTITION_CTX *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Ctx));
    if (!Ctx)
    {
        DeviceIoControl(Dev, IOCTL_LNTVMM_DELETE_PARTITION, &Req, sizeof(Req), NULL, 0, &Ret, NULL);
        CloseHandle(Dev);
        return E_OUTOFMEMORY;
    }
    Ctx->Device = Dev;
    Ctx->PartitionId = Req.PartitionId;
    Ctx->ProcessorCount = 1;
    *Partition = Ctx;
    return S_OK;
}

HRESULT WINAPI WHvSetupPartition(WHV_PARTITION_HANDLE Partition)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_PARTITION_REQ Req;
    DWORD Ret = 0;

    if (!Ctx) return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.ProcessorCount = Ctx->ProcessorCount;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_SETUP_PARTITION, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvDeletePartition(WHV_PARTITION_HANDLE Partition)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_PARTITION_REQ Req;
    DWORD Ret = 0;

    if (!Ctx) return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.ProcessorCount = 0;
    DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_DELETE_PARTITION, &Req, sizeof(Req), NULL, 0, &Ret, NULL);
    CloseHandle(Ctx->Device);
    HeapFree(GetProcessHeap(), 0, Ctx);
    return S_OK;
}

HRESULT WINAPI WHvSetPartitionProperty(WHV_PARTITION_HANDLE Partition, WHV_PARTITION_PROPERTY_CODE PropertyCode,
                                       const VOID *PropertyBuffer, UINT32 PropertyBufferSizeInBytes)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    if (!Ctx || !PropertyBuffer) return E_INVALIDARG;
    if (PropertyCode == WHvPartitionPropertyCodeProcessorCount)
    {
        if (PropertyBufferSizeInBytes < sizeof(UINT32)) return E_INVALIDARG;
        Ctx->ProcessorCount = *(const UINT32 *)PropertyBuffer;
        return S_OK;
    }
    if (PropertyCode == WHvPartitionPropertyCodeExtendedVmExits)
    {
        if (PropertyBufferSizeInBytes < sizeof(UINT64)) return E_INVALIDARG;
        Ctx->ExtendedVmExits = *(const UINT64 *)PropertyBuffer;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT WINAPI WHvGetPartitionProperty(WHV_PARTITION_HANDLE Partition, WHV_PARTITION_PROPERTY_CODE PropertyCode,
                                       VOID *PropertyBuffer, UINT32 PropertyBufferSizeInBytes, UINT32 *WrittenSizeInBytes)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    if (!Ctx || !PropertyBuffer) return E_INVALIDARG;
    if (PropertyCode == WHvPartitionPropertyCodeProcessorCount)
    {
        if (PropertyBufferSizeInBytes < sizeof(UINT32)) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        *(UINT32 *)PropertyBuffer = Ctx->ProcessorCount;
        if (WrittenSizeInBytes) *WrittenSizeInBytes = sizeof(UINT32);
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT WINAPI WHvMapGpaRange(WHV_PARTITION_HANDLE Partition, VOID *SourceAddress,
                              WHV_GUEST_PHYSICAL_ADDRESS GuestAddress, UINT64 SizeInBytes,
                              WHV_MAP_GPA_RANGE_FLAGS Flags)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_GPA_REQ Req;
    DWORD Ret = 0;
    if (!Ctx || !SourceAddress || SizeInBytes == 0) return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.Flags = (uint32_t)Flags;
    Req.GuestPhysicalAddress = GuestAddress;
    Req.HostVirtualAddress = (uint64_t)(ULONG_PTR)SourceAddress;
    Req.SizeInBytes = SizeInBytes;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_MAP_GPA_RANGE, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvUnmapGpaRange(WHV_PARTITION_HANDLE Partition, WHV_GUEST_PHYSICAL_ADDRESS GuestAddress,
                                UINT64 SizeInBytes)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_GPA_REQ Req;
    DWORD Ret = 0;
    if (!Ctx || SizeInBytes == 0) return E_INVALIDARG;
    memset(&Req, 0, sizeof(Req));
    Req.PartitionId = Ctx->PartitionId;
    Req.GuestPhysicalAddress = GuestAddress;
    Req.SizeInBytes = SizeInBytes;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_UNMAP_GPA_RANGE, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvCreateVirtualProcessor(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex, UINT32 Flags)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_VCPU_REQ Req;
    DWORD Ret = 0;
    UNREFERENCED_PARAMETER(Flags);
    if (!Ctx) return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = VpIndex;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_CREATE_VCPU, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvDeleteVirtualProcessor(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_VCPU_REQ Req;
    DWORD Ret = 0;
    if (!Ctx) return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = VpIndex;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_DELETE_VCPU, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvRunVirtualProcessor(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex,
                                      VOID *ExitContext, UINT32 ExitContextSizeInBytes)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_RUN_REQ Req;
    DWORD Ret = 0;
    WHV_RUN_VP_EXIT_CONTEXT *Out = (WHV_RUN_VP_EXIT_CONTEXT *)ExitContext;

    if (!Ctx || !ExitContext || ExitContextSizeInBytes < sizeof(WHV_RUN_VP_EXIT_CONTEXT))
        return E_INVALIDARG;
    memset(&Req, 0, sizeof(Req));
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = VpIndex;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_RUN_VCPU, &Req, sizeof(Req), &Req, sizeof(Req), &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());

    memset(Out, 0, sizeof(*Out));
    Out->ExitReason = (WHV_RUN_VP_EXIT_REASON)Req.Exit.ExitReason;
    Out->VpContext.InstructionLength = (uint8_t)Req.Exit.InstructionLength;
    Out->VpContext.Rip = Req.Exit.Rip;
    Out->VpContext.Rflags = Req.Exit.Rflags;
    if (Req.Exit.ExitReason == LNTVMM_EXIT_IO_PORT)
    {
        Out->Payload[0] = Req.Exit.u.IoPort.PortNumber;
        Out->Payload[1] = Req.Exit.u.IoPort.IsWrite;
        Out->Payload[2] = Req.Exit.u.IoPort.Rax;
        Out->Payload[3] = Req.Exit.u.IoPort.AccessSize;
    }
    else if (Req.Exit.ExitReason == LNTVMM_EXIT_MEMORY)
    {
        Out->Payload[0] = Req.Exit.u.Memory.Gpa;
        Out->Payload[1] = Req.Exit.u.Memory.AccessType;
    }
    else if (Req.Exit.ExitReason == LNTVMM_EXIT_MSR)
    {
        Out->Payload[0] = Req.Exit.u.Msr.MsrNumber;
        Out->Payload[1] = Req.Exit.u.Msr.IsWrite;
        Out->Payload[2] = Req.Exit.u.Msr.Rax;
        Out->Payload[3] = Req.Exit.u.Msr.Rdx;
    }
    return S_OK;
}

HRESULT WINAPI WHvCancelRunVirtualProcessor(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex, UINT32 Flags)
{
    UNREFERENCED_PARAMETER(VpIndex);
    UNREFERENCED_PARAMETER(Flags);
    return Partition ? S_OK : E_INVALIDARG;
}

static uint64_t *SelectRegField(LNTVMM_VCPU_REGS *R, WHV_REGISTER_NAME Name)
{
    switch (Name)
    {
        case WHvX64RegisterRax:    return &R->Rax;
        case WHvX64RegisterRcx:    return &R->Rcx;
        case WHvX64RegisterRdx:    return &R->Rdx;
        case WHvX64RegisterRbx:    return &R->Rbx;
        case WHvX64RegisterRsp:    return &R->Rsp;
        case WHvX64RegisterRbp:    return &R->Rbp;
        case WHvX64RegisterRsi:    return &R->Rsi;
        case WHvX64RegisterRdi:    return &R->Rdi;
        case WHvX64RegisterRip:    return &R->Rip;
        case WHvX64RegisterRflags: return &R->Rflags;
        case WHvX64RegisterCr0:    return &R->Cr0;
        case WHvX64RegisterCr3:    return &R->Cr3;
        case WHvX64RegisterCr4:    return &R->Cr4;
        case WHvX64RegisterEfer:   return &R->Efer;
        default: return NULL;
    }
}

HRESULT WINAPI WHvGetVirtualProcessorRegisters(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex,
                                               const WHV_REGISTER_NAME *RegisterNames, UINT32 RegisterCount,
                                               WHV_REGISTER_VALUE *RegisterValues)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_REGS_REQ Req;
    DWORD Ret = 0;
    UINT32 i;

    if (!Ctx || !RegisterNames || !RegisterValues || RegisterCount == 0)
        return E_INVALIDARG;
    memset(&Req, 0, sizeof(Req));
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = VpIndex;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_GET_REGISTERS, &Req, sizeof(Req), &Req, sizeof(Req), &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());

    for (i = 0; i < RegisterCount; ++i)
    {
        uint64_t *Field = SelectRegField(&Req.Regs, RegisterNames[i]);
        memset(&RegisterValues[i], 0, sizeof(RegisterValues[i]));
        if (Field)
            RegisterValues[i].Reg64 = *Field;
    }
    return S_OK;
}

HRESULT WINAPI WHvSetVirtualProcessorRegisters(WHV_PARTITION_HANDLE Partition, UINT32 VpIndex,
                                               const WHV_REGISTER_NAME *RegisterNames, UINT32 RegisterCount,
                                               const WHV_REGISTER_VALUE *RegisterValues)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_REGS_REQ Req;
    DWORD Ret = 0;
    UINT32 i;

    if (!Ctx || !RegisterNames || !RegisterValues || RegisterCount == 0)
        return E_INVALIDARG;
    memset(&Req, 0, sizeof(Req));
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = VpIndex;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_GET_REGISTERS, &Req, sizeof(Req), &Req, sizeof(Req), &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());

    for (i = 0; i < RegisterCount; ++i)
    {
        uint64_t *Field = SelectRegField(&Req.Regs, RegisterNames[i]);
        if (Field)
            *Field = RegisterValues[i].Reg64;
    }
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_SET_REGISTERS, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT WINAPI WHvRequestInterrupt(WHV_PARTITION_HANDLE Partition, const WHV_INTERRUPT_CONTROL *Interrupt,
                                   UINT32 InterruptControlSize)
{
    WHV_PARTITION_CTX *Ctx = (WHV_PARTITION_CTX *)Partition;
    LNTVMM_INTR_REQ Req;
    DWORD Ret = 0;
    if (!Ctx || !Interrupt || InterruptControlSize < sizeof(WHV_INTERRUPT_CONTROL))
        return E_INVALIDARG;
    Req.PartitionId = Ctx->PartitionId;
    Req.VpIndex = Interrupt->Destination;
    Req.Vector = Interrupt->Vector;
    Req.TriggerMode = 0;
    if (!DeviceIoControl(Ctx->Device, IOCTL_LNTVMM_REQUEST_INTERRUPT, &Req, sizeof(Req), NULL, 0, &Ret, NULL))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, LPVOID Reserved)
{
    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Reason);
    UNREFERENCED_PARAMETER(Reserved);
    return TRUE;
}
