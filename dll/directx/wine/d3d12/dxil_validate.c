/*
 * PROJECT:     LiberNT Direct3D 12 runtime
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXIL program header and DXBC shader chunk validation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "dxil_validate.h"

static uint32_t d3d12_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

int d3d12_validate_dxil_chunk(const uint8_t *chunk, uint32_t chunk_size, uint32_t *size_dwords_out)
{
    uint32_t size_dwords;
    uint32_t dxil_magic;
    uint32_t dxil_version;
    uint32_t bitcode_offset;
    uint32_t bitcode_size;
    uint32_t program_bytes;
    uint32_t bitcode_start;
    uint32_t bitcode_magic;

    if (!chunk || chunk_size < D3D12_DXIL_PROGRAM_HEADER_BYTES)
        return 0;

    size_dwords = d3d12_read_le32(chunk + 4U);
    if (size_dwords < D3D12_DXIL_PROGRAM_HEADER_DWORDS || size_dwords > chunk_size / 4U)
        return 0;

    dxil_magic = d3d12_read_le32(chunk + 8U);
    if (dxil_magic != D3D12_DXIL_MAGIC)
        return 0;

    dxil_version = d3d12_read_le32(chunk + 12U);
    if (((dxil_version >> 8) & 0xFFU) == 0U)
        return 0;

    bitcode_offset = d3d12_read_le32(chunk + 16U);
    bitcode_size = d3d12_read_le32(chunk + 20U);

    if (bitcode_offset < D3D12_DXIL_BITCODE_OFFSET_MIN || (bitcode_offset & 3U) != 0U)
        return 0;

    program_bytes = size_dwords * 4U;
    if (bitcode_offset > program_bytes - 8U)
        return 0;

    bitcode_start = 8U + bitcode_offset;
    if (bitcode_size < 4U || bitcode_size > program_bytes - bitcode_start)
        return 0;

    bitcode_magic = d3d12_read_le32(chunk + bitcode_start);
    if (bitcode_magic != D3D12_LLVM_BITCODE_MAGIC)
        return 0;

    if (size_dwords_out)
        *size_dwords_out = size_dwords;
    return 1;
}

int d3d12_validate_dxbc_program_chunk(const uint8_t *chunk, uint32_t chunk_size, uint32_t *size_dwords_out)
{
    uint32_t size_dwords;

    if (!chunk || chunk_size < 8U)
        return 0;

    size_dwords = d3d12_read_le32(chunk + 4U);
    if (size_dwords < 2U || size_dwords > chunk_size / 4U)
        return 0;

    if (size_dwords_out)
        *size_dwords_out = size_dwords;
    return 1;
}

int d3d12_validate_dxbc_container_header(const uint8_t *data, size_t byte_length, uint32_t *total_size_out)
{
    uint32_t total_size;
    uint32_t chunk_count;

    if (!data || byte_length < 32U)
        return 0;
    if (d3d12_read_le32(data) != 0x43425844U)
        return 0;

    total_size = d3d12_read_le32(data + 24U);
    if (total_size < 32U || (size_t)total_size > byte_length)
        return 0;

    chunk_count = d3d12_read_le32(data + 28U);
    if (chunk_count > (total_size - 32U) / 4U)
        return 0;

    if (total_size_out)
        *total_size_out = total_size;
    return 1;
}

int d3d12_find_dxil_program_in_container(const uint8_t *container, uint32_t container_size,
                                         uint32_t *program_offset_out, uint32_t *size_dwords_out)
{
    uint32_t total_size = 0;
    uint32_t chunk_count;
    uint32_t i;

    if (!d3d12_validate_dxbc_container_header(container, container_size, &total_size))
        return 0;

    chunk_count = d3d12_read_le32(container + 28U);
    for (i = 0; i < chunk_count; ++i)
    {
        uint32_t offset = d3d12_read_le32(container + 32U + i * 4U);
        uint32_t tag;
        uint32_t chunk_size;
        uint32_t dwords = 0;

        if (offset > total_size - 8U)
            return 0;
        tag = d3d12_read_le32(container + offset);
        chunk_size = d3d12_read_le32(container + offset + 4U);
        if (chunk_size > total_size - offset - 8U)
            return 0;
        if (tag == D3D12_DXIL_MAGIC)
        {
            if (!d3d12_validate_dxil_chunk(container + offset + 8U, chunk_size, &dwords))
                return 0;
            if (program_offset_out)
                *program_offset_out = offset + 8U;
            if (size_dwords_out)
                *size_dwords_out = dwords;
            return 1;
        }
    }
    return 0;
}
