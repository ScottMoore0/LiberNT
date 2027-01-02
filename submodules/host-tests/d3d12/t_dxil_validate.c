/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXIL program header and DXBC shader chunk validation tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "dll/directx/wine/d3d12/dxil_validate.c"

static void
WriteLe32(uint8_t *Dst, uint32_t Value)
{
    Dst[0] = (uint8_t)(Value & 0xFFU);
    Dst[1] = (uint8_t)((Value >> 8) & 0xFFU);
    Dst[2] = (uint8_t)((Value >> 16) & 0xFFU);
    Dst[3] = (uint8_t)((Value >> 24) & 0xFFU);
}

static void
BuildValidDxil(uint8_t *Buf, uint32_t ProgramVersion, uint32_t SizeDwords,
               uint32_t DxilMagic, uint32_t DxilVersion,
               uint32_t BitcodeOffset, uint32_t BitcodeSize, uint32_t BitcodeMagic)
{
    memset(Buf, 0, 64);
    WriteLe32(Buf + 0, ProgramVersion);
    WriteLe32(Buf + 4, SizeDwords);
    WriteLe32(Buf + 8, DxilMagic);
    WriteLe32(Buf + 12, DxilVersion);
    WriteLe32(Buf + 16, BitcodeOffset);
    WriteLe32(Buf + 20, BitcodeSize);
    if (BitcodeOffset <= 52U)
        WriteLe32(Buf + 8U + BitcodeOffset, BitcodeMagic);
}

int main(void)
{
    uint8_t Buf[64];
    uint32_t Dwords = 0;

    /* Valid SM 6.0 compute shader DXIL header + LLVM bitcode magic */
    BuildValidDxil(Buf, 0x00050060U, 8U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 8U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 32U, &Dwords) == 1);
    HOST_CHECK(Dwords == 8U);

    /* Valid with larger BitcodeHeaderOffset (20 bytes, 4-byte aligned) */
    BuildValidDxil(Buf, 0x00060066U, 9U, D3D12_DXIL_MAGIC, 0x0106U, 20U, 8U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 36U, &Dwords) == 1);
    HOST_CHECK(Dwords == 9U);

    /* NULL pointer or truncated header (<24 bytes) */
    HOST_CHECK(d3d12_validate_dxil_chunk(NULL, 32U, &Dwords) == 0);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 8U, &Dwords) == 0);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 23U, &Dwords) == 0);

    /* SizeInUint32 < 6 or > chunk_size / 4 */
    BuildValidDxil(Buf, 0x00050060U, 5U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 32U, &Dwords) == 0);
    BuildValidDxil(Buf, 0x00050060U, 99U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 32U, &Dwords) == 0);

    /* Invalid DxilMagic */
    BuildValidDxil(Buf, 0x00050060U, 7U, 0xDEADBEEFU, 0x0100U, 16U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);

    /* Zero DXIL major version */
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0000U, 16U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);

    /* Bitcode offset too small, unaligned, or beyond program size (overflow-safe) */
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 12U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);
    BuildValidDxil(Buf, 0x00050060U, 8U, D3D12_DXIL_MAGIC, 0x0100U, 18U, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 32U, &Dwords) == 0);
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 0xFFFFFFFCU, 4U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);

    /* Bitcode size < 4 or extending past program_bytes */
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 3U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 8U, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 0xFFFFFFFFU, D3D12_LLVM_BITCODE_MAGIC);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);

    /* Wrong LLVM bitcode magic */
    BuildValidDxil(Buf, 0x00050060U, 7U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 4U, 0x58585858U);
    HOST_CHECK(d3d12_validate_dxil_chunk(Buf, 28U, &Dwords) == 0);

    /* Legacy DXBC SHDR/SHEX program chunk validation */
    memset(Buf, 0, sizeof(Buf));
    WriteLe32(Buf + 0, 0x00050050U);
    WriteLe32(Buf + 4, 4U);
    HOST_CHECK(d3d12_validate_dxbc_program_chunk(Buf, 16U, &Dwords) == 1 && Dwords == 4U);
    HOST_CHECK(d3d12_validate_dxbc_program_chunk(NULL, 16U, &Dwords) == 0);
    HOST_CHECK(d3d12_validate_dxbc_program_chunk(Buf, 7U, &Dwords) == 0);
    HOST_CHECK(d3d12_validate_dxbc_program_chunk(Buf, 12U, &Dwords) == 0);
    WriteLe32(Buf + 4, 1U);
    HOST_CHECK(d3d12_validate_dxbc_program_chunk(Buf, 16U, &Dwords) == 0);

    {
        uint8_t Cont[128];
        uint32_t Total = 0;
        uint32_t Off = 0;
        uint32_t Pw = 0;

        memset(Cont, 0, sizeof(Cont));
        WriteLe32(Cont + 0, 0x43425844U);
        WriteLe32(Cont + 24, 80U);
        WriteLe32(Cont + 28, 1U);
        WriteLe32(Cont + 32, 40U);
        WriteLe32(Cont + 40, D3D12_DXIL_MAGIC);
        WriteLe32(Cont + 44, 32U);
        BuildValidDxil(Cont + 48, 0x00050060U, 8U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 8U, D3D12_LLVM_BITCODE_MAGIC);

        HOST_CHECK(d3d12_validate_dxbc_container_header(Cont, 80U, &Total) == 1 && Total == 80U);
        HOST_CHECK(d3d12_validate_dxbc_container_header(NULL, 80U, &Total) == 0);
        HOST_CHECK(d3d12_validate_dxbc_container_header(Cont, 31U, &Total) == 0);
        HOST_CHECK(d3d12_validate_dxbc_container_header(Cont, 79U, &Total) == 0);

        HOST_CHECK(d3d12_find_dxil_program_in_container(Cont, 80U, &Off, &Pw) == 1);
        HOST_CHECK(Off == 48U && Pw == 8U);

        WriteLe32(Cont + 32, 76U);
        WriteLe32(Cont + 76, D3D12_DXIL_MAGIC);
        WriteLe32(Cont + 80, 32U);
        BuildValidDxil(Cont + 84, 0x00050060U, 8U, D3D12_DXIL_MAGIC, 0x0100U, 16U, 8U, D3D12_LLVM_BITCODE_MAGIC);
        HOST_CHECK(d3d12_find_dxil_program_in_container(Cont, 80U, &Off, &Pw) == 0);

        WriteLe32(Cont + 32, 40U);
        WriteLe32(Cont + 44, 64U);
        HOST_CHECK(d3d12_find_dxil_program_in_container(Cont, 80U, &Off, &Pw) == 0);

        WriteLe32(Cont + 44, 32U);
        WriteLe32(Cont + 40, 0x52444853U);
        HOST_CHECK(d3d12_find_dxil_program_in_container(Cont, 80U, &Off, &Pw) == 0);

        WriteLe32(Cont + 40, D3D12_DXIL_MAGIC);
        WriteLe32(Cont + 48 + 8, 0xBAD00000U);
        HOST_CHECK(d3d12_find_dxil_program_in_container(Cont, 80U, &Off, &Pw) == 0);

        WriteLe32(Cont + 28, 100U);
        HOST_CHECK(d3d12_validate_dxbc_container_header(Cont, 80U, &Total) == 0);

        WriteLe32(Cont + 28, 1U);
        WriteLe32(Cont + 0, 0x11223344U);
        HOST_CHECK(d3d12_validate_dxbc_container_header(Cont, 80U, &Total) == 0);
    }

    return HOST_CHECK_DONE();
}
