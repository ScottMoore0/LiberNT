/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Linux bzImage boot-protocol parser, E820 map, virtio-mmio, 9P2000.L & vsock
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "lntvm.h"

static uint16_t RdLe16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t RdLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void WrLe16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void WrLe32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}

int LntVmValidateBzImage(const uint8_t *Image, size_t ImageSize, uint32_t *SetupBytesOut, uint16_t *BootProtoOut)
{
    uint8_t SetupSects;
    uint32_t Magic, SetupBytes;
    uint16_t Proto;

    if (!Image || ImageSize < 0x260U)
        return 0;
    if (RdLe16(Image + 0x1FEU) != 0xAA55U)
        return 0;
    Magic = RdLe32(Image + 0x202U);
    if (Magic != LNTVM_LINUX_BOOT_MAGIC)
        return 0;
    Proto = RdLe16(Image + 0x206U);
    if (Proto < 0x020CU)
        return 0;
    SetupSects = Image[0x1F1U];
    if (SetupSects == 0)
        SetupSects = 4;
    SetupBytes = ((uint32_t)SetupSects + 1U) * 512U;
    if (SetupBytes >= ImageSize)
        return 0;
    if (SetupBytesOut) *SetupBytesOut = SetupBytes;
    if (BootProtoOut) *BootProtoOut = Proto;
    return 1;
}

size_t LntVmBuildE820Map(uint64_t RamBytes, LNTVM_E820_ENTRY *Entries, size_t MaxEntries)
{
    size_t Count = 0;
    const uint64_t MmioHoleStart = 0xC0000000ULL; /* 3 GiB */
    const uint64_t HighMemStart  = 0x100000000ULL; /* 4 GiB */

    if (!Entries || MaxEntries < 3 || RamBytes < 0x200000ULL)
        return 0;
    /* Low conventional RAM: 0 .. 639 KiB */
    Entries[Count].Addr = 0;
    Entries[Count].Size = 0x9FC00ULL;
    Entries[Count].Type = 1;
    ++Count;

    /* Extended RAM starting at 1 MiB up to min(RamBytes, 3 GiB) */
    {
        uint64_t LowEnd = (RamBytes < MmioHoleStart) ? RamBytes : MmioHoleStart;
        Entries[Count].Addr = 0x100000ULL;
        Entries[Count].Size = LowEnd - 0x100000ULL;
        Entries[Count].Type = 1;
        ++Count;
    }

    /* High RAM above 4 GiB PCI/MMIO hole */
    if (RamBytes > MmioHoleStart && Count < MaxEntries)
    {
        Entries[Count].Addr = HighMemStart;
        Entries[Count].Size = RamBytes - MmioHoleStart;
        Entries[Count].Type = 1;
        ++Count;
    }
    return Count;
}

void LntVmVirtioInit(LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t DeviceId)
{
    memset(Dev, 0, sizeof(*Dev));
    Dev->DeviceId = DeviceId;
    Dev->VendorId = 0x544E4C56U; /* "VLNT" */
}

uint32_t LntVmVirtioMmioRead(const LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t Offset)
{
    if (!Dev) return 0;
    switch (Offset)
    {
        case VIRTIO_MMIO_MAGIC_VALUE: return LNTVM_VIRTIO_MMIO_MAGIC;
        case VIRTIO_MMIO_VERSION:     return LNTVM_VIRTIO_MMIO_VERSION;
        case VIRTIO_MMIO_DEVICE_ID:   return Dev->DeviceId;
        case VIRTIO_MMIO_VENDOR_ID:   return Dev->VendorId;
        case VIRTIO_MMIO_STATUS:      return Dev->Status;
        default:                      return 0;
    }
}

void LntVmVirtioMmioWrite(LNTVM_VIRTIO_MMIO_DEV *Dev, uint32_t Offset, uint32_t Value)
{
    if (!Dev) return;
    if (Offset == VIRTIO_MMIO_STATUS)
    {
        if (Value == 0)
            Dev->Status = 0; /* VirtIO device reset */
        else
            Dev->Status = Value;
    }
}

size_t LntVmHandleP9Version(const uint8_t *Req, size_t ReqSize, uint8_t *Resp, size_t RespCap)
{
    uint32_t MsgSize, Msize;
    uint16_t Tag, VerLen;
    static const char Ver[] = "9P2000.L";
    const size_t RespLen = 7 + 4 + 2 + 8;

    if (!Req || !Resp || ReqSize < 13 || RespCap < RespLen)
        return 0;
    MsgSize = RdLe32(Req + 0);
    if (MsgSize > ReqSize || Req[4] != P9_TVERSION)
        return 0;
    Tag = RdLe16(Req + 5);
    Msize = RdLe32(Req + 7);
    VerLen = RdLe16(Req + 11);
    if (13U + VerLen > MsgSize)
        return 0;
    if (Msize > 65536U)
        Msize = 65536U;

    WrLe32(Resp + 0, (uint32_t)RespLen);
    Resp[4] = P9_RVERSION;
    WrLe16(Resp + 5, Tag);
    WrLe32(Resp + 7, Msize);
    WrLe16(Resp + 11, 8);
    memcpy(Resp + 13, Ver, 8);
    return RespLen;
}

int LntVmValidateVsockHeader(const LNTVM_VSOCK_HDR *Hdr, size_t PayloadBytes)
{
    if (!Hdr) return 0;
    if (Hdr->Len != PayloadBytes) return 0;
    if (Hdr->Op != VIRTIO_VSOCK_OP_REQUEST && Hdr->Op != VIRTIO_VSOCK_OP_RESPONSE &&
        Hdr->Op != VIRTIO_VSOCK_OP_RW && Hdr->Op != VIRTIO_VSOCK_OP_CREDIT_UPDATE)
        return 0;
    return 1;
}
