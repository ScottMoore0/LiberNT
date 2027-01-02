/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Tests DXIL container header and bitcode validation in CreateComputePipelineState
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "d3d12_apitest.h"
#include <string.h>

static UINT
BuildDxbcSingleChunk(BYTE *Out, UINT OutSize, const char Tag[4], const void *Payload, UINT PayloadSize)
{
    UINT Total = 36u + 8u + PayloadSize;
    UINT Offset = 36u;

    if (Total > OutSize)
        return 0;

    memset(Out, 0, Total);
    memcpy(Out, "DXBC", 4);
    *(UINT *)(Out + 20) = 1u;
    *(UINT *)(Out + 24) = Total;
    *(UINT *)(Out + 28) = 1u;
    *(UINT *)(Out + 32) = Offset;
    memcpy(Out + Offset, Tag, 4);
    *(UINT *)(Out + Offset + 4) = PayloadSize;
    if (PayloadSize)
        memcpy(Out + Offset + 8, Payload, PayloadSize);
    return Total;
}

START_TEST(dxil_container)
{
    ID3D12Device *Device;
    BYTE Blob[128];
    UINT Payload[8];
    UINT BlobSize;
    D3D12_COMPUTE_PIPELINE_STATE_DESC Desc;
    ID3D12PipelineState *Pso;
    HRESULT Hr;

    Device = d3d12_test_create_device();
    if (!Device)
    {
        skip("No Direct3D 12 device\n");
        return;
    }

    /* 1. Truncated 8-byte DXIL chunk */
    Payload[0] = 0x00050060u;
    Payload[1] = 2u;
    BlobSize = BuildDxbcSingleChunk(Blob, sizeof(Blob), "DXIL", Payload, 8u);
    memset(&Desc, 0, sizeof(Desc));
    Desc.CS.pShaderBytecode = Blob;
    Desc.CS.BytecodeLength = BlobSize;
    Pso = NULL;
    Hr = Device->CreateComputePipelineState(&Desc, IID_PPV_ARGS(&Pso));
    ok(Hr == E_INVALIDARG && !Pso, "truncated DXIL: hr %#lx, pso %p\n", Hr, Pso);
    if (Pso) Pso->Release();

    /* 2. Bad DxilMagic */
    Payload[0] = 0x00050060u;
    Payload[1] = 7u;
    Payload[2] = 0xDEADBEEFu;
    Payload[3] = 0x0100u;
    Payload[4] = 16u;
    Payload[5] = 4u;
    Payload[6] = 0xDEC04342u;
    BlobSize = BuildDxbcSingleChunk(Blob, sizeof(Blob), "DXIL", Payload, 28u);
    Desc.CS.BytecodeLength = BlobSize;
    Pso = NULL;
    Hr = Device->CreateComputePipelineState(&Desc, IID_PPV_ARGS(&Pso));
    ok(Hr == E_INVALIDARG && !Pso, "bad DxilMagic: hr %#lx, pso %p\n", Hr, Pso);
    if (Pso) Pso->Release();

    /* 3. Truncated bitcode size extending beyond chunk */
    Payload[2] = 0x4C495844u;
    Payload[5] = 100u;
    BlobSize = BuildDxbcSingleChunk(Blob, sizeof(Blob), "DXIL", Payload, 28u);
    Desc.CS.BytecodeLength = BlobSize;
    Pso = NULL;
    Hr = Device->CreateComputePipelineState(&Desc, IID_PPV_ARGS(&Pso));
    ok(Hr == E_INVALIDARG && !Pso, "overflow bitcode size: hr %#lx, pso %p\n", Hr, Pso);
    if (Pso) Pso->Release();

    /* 4. Invalid LLVM bitcode magic */
    Payload[5] = 4u;
    Payload[6] = 0x58585858u;
    BlobSize = BuildDxbcSingleChunk(Blob, sizeof(Blob), "DXIL", Payload, 28u);
    Desc.CS.BytecodeLength = BlobSize;
    Pso = NULL;
    Hr = Device->CreateComputePipelineState(&Desc, IID_PPV_ARGS(&Pso));
    ok(Hr == E_INVALIDARG && !Pso, "bad bitcode magic: hr %#lx, pso %p\n", Hr, Pso);
    if (Pso) Pso->Release();

    /* 5. Declared SizeInUint32 exceeding chunk size */
    Payload[1] = 99u;
    Payload[6] = 0xDEC04342u;
    BlobSize = BuildDxbcSingleChunk(Blob, sizeof(Blob), "DXIL", Payload, 28u);
    Desc.CS.BytecodeLength = BlobSize;
    Pso = NULL;
    Hr = Device->CreateComputePipelineState(&Desc, IID_PPV_ARGS(&Pso));
    ok(Hr == E_INVALIDARG && !Pso, "SizeInUint32 > chunk: hr %#lx, pso %p\n", Hr, Pso);
    if (Pso) Pso->Release();

    Device->Release();
}
