/*
 * PROJECT:     LiberNT Direct3D 12 runtime
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXIL program header and DXBC shader chunk validation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_D3D12_DXIL_VALIDATE_H
#define LIBERNT_D3D12_DXIL_VALIDATE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_DXIL_PROGRAM_HEADER_BYTES     24U
#define D3D12_DXIL_PROGRAM_HEADER_DWORDS    6U
#define D3D12_DXIL_MAGIC                    0x4C495844U /* "DXIL" */
#define D3D12_DXIL_BITCODE_OFFSET_MIN       16U
#define D3D12_LLVM_BITCODE_MAGIC            0xDEC04342U /* 'B','C',0xC0,0xDE */

/*
 * Validates a DXIL chunk payload (the bytes immediately after the 8-byte chunk
 * tag/size header). On success, stores SizeInUint32 in *size_dwords_out (if
 * non-NULL) and returns 1. Returns 0 on any malformed header or out-of-bounds
 * bitcode range.
 */
int d3d12_validate_dxil_chunk(const uint8_t *chunk, uint32_t chunk_size, uint32_t *size_dwords_out);

/*
 * Validates a legacy DXBC SHDR/SHEX program chunk payload (minimum 2 DWORDs,
 * declared SizeInUint32 fits inside chunk_size). Returns 1 on success, 0 on
 * error.
 */
int d3d12_validate_dxbc_program_chunk(const uint8_t *chunk, uint32_t chunk_size, uint32_t *size_dwords_out);

int d3d12_validate_dxbc_container_header(const uint8_t *data, size_t byte_length, uint32_t *total_size_out);

int d3d12_find_dxil_program_in_container(const uint8_t *container, uint32_t container_size,
                                         uint32_t *program_offset_out, uint32_t *size_dwords_out);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_D3D12_DXIL_VALIDATE_H */
