/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Linux x86-64 bzImage loader, E820/long-mode page tables, VirtIO-BLK & VSOCK
 */

#include <string.h>
#include "linux_boot.h"

static uint16_t Rd16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t Rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void Wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void Wr64(uint8_t *p, uint64_t v)
{
    Wr32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    Wr32(p + 4, (uint32_t)(v >> 32));
}

int LntVmLoadBzImage(uint8_t *GuestRam, size_t RamSize,
                     const uint8_t *BzImage, size_t BzSize,
                     const uint8_t *Initrd, size_t InitrdSize,
                     const char *Cmdline, LNTVM_BOOT_STATE *OutState)
{
    uint8_t SetupSects;
    size_t SetupBytes;
    size_t PayloadBytes;
    uint16_t ProtoVer;
    uint8_t *ZeroPage;
    LNTVM_E820_ENTRY *E820;
    uint64_t *Pml4, *Pdpt, *Pd;
    uint32_t i;
    uint64_t InitrdGpa = 0;

    if (!GuestRam || !BzImage || !OutState || RamSize < 0x400000U || BzSize < 0x260U)
        return 0;

    /* Verify Linux x86 boot header magic "HdrS" at offset 0x202 */
    if (Rd32(BzImage + 0x202U) != 0x53726448U)
        return 0;

    ProtoVer = Rd16(BzImage + 0x206U);
    if (ProtoVer < 0x020CU)
        return 0;

    SetupSects = BzImage[0x1F1U];
    if (SetupSects == 0U)
        SetupSects = 4U;
    SetupBytes = ((size_t)SetupSects + 1U) * 512U;
    if (SetupBytes >= BzSize)
        return 0;
    PayloadBytes = BzSize - SetupBytes;
    if (LNTVM_KERNEL_LOAD_GPA + PayloadBytes > RamSize)
        return 0;

    /* Zero-page boot_params at 0x7000 */
    ZeroPage = GuestRam + LNTVM_BOOT_PARAMS_GPA;
    memset(ZeroPage, 0, 4096U);
    memcpy(ZeroPage + 0x1F1U, BzImage + 0x1F1U, (SetupBytes > 0x290U) ? (0x290U - 0x1F1U) : (SetupBytes - 0x1F1U));

    /* Copy protected-mode/64-bit kernel payload to 1 MiB */
    memcpy(GuestRam + LNTVM_KERNEL_LOAD_GPA, BzImage + SetupBytes, PayloadBytes);

    /* Loader type: undefined/custom (0xFF), loadflags: LOADED_HIGH | CAN_USE_HEAP */
    ZeroPage[0x210U] = 0xFFU;
    ZeroPage[0x211U] |= 0x81U;

    /* Copy kernel command line at 0x20000 */
    if (Cmdline)
    {
        size_t CmdLen = strlen(Cmdline);
        if (CmdLen > 4095U) CmdLen = 4095U;
        memcpy(GuestRam + LNTVM_CMDLINE_GPA, Cmdline, CmdLen);
        GuestRam[LNTVM_CMDLINE_GPA + CmdLen] = 0;
        Wr32(ZeroPage + 0x228U, (uint32_t)LNTVM_CMDLINE_GPA);
    }

    /* Place initramfs near top of guest RAM (page-aligned) */
    if (Initrd && InitrdSize > 0U)
    {
        size_t AlignedSize = (InitrdSize + 4095U) & ~(size_t)4095U;
        if (LNTVM_KERNEL_LOAD_GPA + PayloadBytes + AlignedSize > RamSize)
            return 0;
        InitrdGpa = (uint64_t)(RamSize - AlignedSize);
        memcpy(GuestRam + InitrdGpa, Initrd, InitrdSize);
        Wr32(ZeroPage + 0x218U, (uint32_t)InitrdGpa);
        Wr32(ZeroPage + 0x21CU, (uint32_t)InitrdSize);
    }

    /* Populate E820 map (offset 0x1E8 count, 0x2D0 table) */
    ZeroPage[0x1E8U] = 2U;
    E820 = (LNTVM_E820_ENTRY *)(ZeroPage + 0x2D0U);
    E820[0].Addr = 0ULL;
    E820[0].Size = 0x9FC00ULL;
    E820[0].Type = LNTVM_E820_RAM;
    E820[1].Addr = 0x100000ULL;
    E820[1].Size = (uint64_t)RamSize - 0x100000ULL;
    E820[1].Type = LNTVM_E820_RAM;

    /* Build 1 GiB identity-mapped 2 MiB long-mode page tables (PML4 -> PDPT -> PD) */
    Pml4 = (uint64_t *)(GuestRam + LNTVM_PML4_GPA);
    Pdpt = (uint64_t *)(GuestRam + LNTVM_PDPT_GPA);
    Pd   = (uint64_t *)(GuestRam + LNTVM_PD_GPA);
    memset(Pml4, 0, 4096U);
    memset(Pdpt, 0, 4096U);
    memset(Pd, 0, 4096U);
    Wr64((uint8_t *)&Pml4[0], LNTVM_PDPT_GPA | 0x03ULL);
    Wr64((uint8_t *)&Pdpt[0], LNTVM_PD_GPA | 0x03ULL);
    for (i = 0; i < 512U; ++i)
        Wr64((uint8_t *)&Pd[i], ((uint64_t)i << 21) | 0x83ULL); /* P | RW | PS(2MiB) */

    memset(OutState, 0, sizeof(*OutState));
    OutState->EntryRip = LNTVM_KERNEL_LOAD_GPA + 0x200ULL; /* 64-bit startup_64 entry */
    OutState->BootParamsGpa = LNTVM_BOOT_PARAMS_GPA;
    OutState->Cr3 = LNTVM_PML4_GPA;
    OutState->InitrdGpa = InitrdGpa;
    OutState->InitrdSize = (uint32_t)InitrdSize;
    OutState->ProtocolVersion = ProtoVer;
    return 1;
}

uint8_t LntVmVirtioBlkExecute(uint8_t *DiskImage, size_t DiskBytes,
                              const VIRTIO_BLK_REQ_HDR *Req,
                              uint8_t *DataBuf, size_t DataLen)
{
    uint64_t ByteOffset;

    if (!DiskImage || !Req)
        return VIRTIO_BLK_S_IOERR;
    if (Req->Type == VIRTIO_BLK_T_FLUSH)
        return VIRTIO_BLK_S_OK;
    if (Req->Type != VIRTIO_BLK_T_IN && Req->Type != VIRTIO_BLK_T_OUT)
        return VIRTIO_BLK_S_UNSUPP;
    if (!DataBuf || DataLen == 0U || (DataLen & 511U) != 0U)
        return VIRTIO_BLK_S_IOERR;
    if (Req->Sector > (DiskBytes / 512U))
        return VIRTIO_BLK_S_IOERR;

    ByteOffset = Req->Sector * 512ULL;
    if (ByteOffset + DataLen > DiskBytes || ByteOffset + DataLen < ByteOffset)
        return VIRTIO_BLK_S_IOERR;

    if (Req->Type == VIRTIO_BLK_T_IN)
        memcpy(DataBuf, DiskImage + ByteOffset, DataLen);
    else
        memcpy(DiskImage + ByteOffset, DataBuf, DataLen);
    return VIRTIO_BLK_S_OK;
}

int LntVmVirtioVsockHandle(const VIRTIO_VSOCK_HDR *RxHdr, VIRTIO_VSOCK_HDR *TxHdr)
{
    if (!RxHdr || !TxHdr || RxHdr->Type != VIRTIO_VSOCK_TYPE_STREAM)
        return 0;

    memset(TxHdr, 0, sizeof(*TxHdr));
    TxHdr->SrcCid = RxHdr->DstCid;
    TxHdr->DstCid = RxHdr->SrcCid;
    TxHdr->SrcPort = RxHdr->DstPort;
    TxHdr->DstPort = RxHdr->SrcPort;
    TxHdr->Type = VIRTIO_VSOCK_TYPE_STREAM;
    TxHdr->BufAlloc = 65536U;

    if (RxHdr->Op == VIRTIO_VSOCK_OP_REQUEST)
    {
        TxHdr->Op = VIRTIO_VSOCK_OP_RESPONSE;
        return 1;
    }
    if (RxHdr->Op == VIRTIO_VSOCK_OP_RW)
    {
        TxHdr->Op = VIRTIO_VSOCK_OP_CREDIT_UPD;
        TxHdr->FwdCnt = RxHdr->FwdCnt + RxHdr->Len;
        return 1;
    }
    if (RxHdr->Op == VIRTIO_VSOCK_OP_SHUTDOWN)
    {
        TxHdr->Op = VIRTIO_VSOCK_OP_RST;
        return 1;
    }
    return 0;
}
