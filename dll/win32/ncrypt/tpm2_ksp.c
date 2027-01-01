/*
 * PROJECT:     LiberNT New Cryptographic Library (ncrypt.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Hardware TPM 2.0 Platform Crypto Provider command framing & device transport
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "tpm2_ksp.h"

static void PutBe16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFU);
}

static void PutBe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static uint16_t GetBe16(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

static uint32_t GetBe32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int Tpm2ParseResponseHeader(const uint8_t *Response, size_t ResponseSize, TPM2_RESPONSE_HEADER *Header)
{
    if (!Response || !Header || ResponseSize < 10)
        return 0;
    Header->Tag = GetBe16(Response);
    Header->Size = GetBe32(Response + 2);
    Header->ResponseCode = GetBe32(Response + 6);
    if (Header->Size < 10 || Header->Size > ResponseSize)
        return 0;
    if (Header->Tag != TPM2_ST_NO_SESSIONS && Header->Tag != TPM2_ST_SESSIONS)
        return 0;
    return 1;
}

size_t Tpm2BuildGetRandom(uint8_t *Buffer, size_t Capacity, uint16_t BytesRequested)
{
    if (!Buffer || Capacity < 12 || BytesRequested == 0)
        return 0;
    PutBe16(Buffer + 0, TPM2_ST_NO_SESSIONS);
    PutBe32(Buffer + 2, 12);
    PutBe32(Buffer + 6, TPM2_CC_GET_RANDOM);
    PutBe16(Buffer + 10, BytesRequested);
    return 12;
}

int Tpm2ParseGetRandomResponse(const uint8_t *Response, size_t ResponseSize,
                               uint8_t *RandomOut, size_t RandomCapacity, size_t *RandomLenOut)
{
    TPM2_RESPONSE_HEADER Hdr;
    uint16_t Len;

    if (!RandomOut || !RandomLenOut || !Tpm2ParseResponseHeader(Response, ResponseSize, &Hdr))
        return 0;
    if (Hdr.ResponseCode != TPM2_RC_SUCCESS || Hdr.Size < 12)
        return 0;
    Len = GetBe16(Response + 10);
    if ((size_t)Len > Hdr.Size - 12 || (size_t)Len > RandomCapacity)
        return 0;
    memcpy(RandomOut, Response + 12, Len);
    *RandomLenOut = Len;
    return 1;
}

size_t Tpm2BuildPcrReadSha256(uint8_t *Buffer, size_t Capacity, uint32_t PcrMask)
{
    if (!Buffer || Capacity < 20)
        return 0;
    PutBe16(Buffer + 0, TPM2_ST_NO_SESSIONS);
    PutBe32(Buffer + 2, 20);
    PutBe32(Buffer + 6, TPM2_CC_PCR_READ);
    PutBe32(Buffer + 10, 1); /* TPML_PCR_SELECTION.count = 1 */
    PutBe16(Buffer + 14, TPM2_ALG_SHA256);
    Buffer[16] = 3; /* sizeofSelect = 3 (24 PCRs) */
    Buffer[17] = (uint8_t)(PcrMask & 0xFFU);
    Buffer[18] = (uint8_t)((PcrMask >> 8) & 0xFFU);
    Buffer[19] = (uint8_t)((PcrMask >> 16) & 0xFFU);
    return 20;
}

int Tpm2ParsePcrReadResponse(const uint8_t *Response, size_t ResponseSize,
                             uint32_t *UpdateCounterOut, uint8_t *DigestsOut,
                             size_t MaxDigests, size_t *DigestCountOut)
{
    TPM2_RESPONSE_HEADER Hdr;
    size_t Pos = 10;
    uint32_t SelCount, DigCount, i;

    if (!DigestsOut || !DigestCountOut || !Tpm2ParseResponseHeader(Response, ResponseSize, &Hdr))
        return 0;
    if (Hdr.ResponseCode != TPM2_RC_SUCCESS || Hdr.Size < 18)
        return 0;
    if (UpdateCounterOut)
        *UpdateCounterOut = GetBe32(Response + Pos);
    Pos += 4;
    SelCount = GetBe32(Response + Pos);
    Pos += 4;
    for (i = 0; i < SelCount; ++i)
    {
        uint8_t SelSize;
        if (Pos + 3 > Hdr.Size)
            return 0;
        SelSize = Response[Pos + 2];
        Pos += 3 + SelSize;
        if (Pos > Hdr.Size)
            return 0;
    }
    if (Pos + 4 > Hdr.Size)
        return 0;
    DigCount = GetBe32(Response + Pos);
    Pos += 4;
    if (DigCount > MaxDigests)
        return 0;
    for (i = 0; i < DigCount; ++i)
    {
        uint16_t DigLen;
        if (Pos + 2 > Hdr.Size)
            return 0;
        DigLen = GetBe16(Response + Pos);
        Pos += 2;
        if (DigLen != 32 || Pos + DigLen > Hdr.Size)
            return 0;
        memcpy(DigestsOut + (size_t)i * 32, Response + Pos, 32);
        Pos += 32;
    }
    *DigestCountOut = DigCount;
    return 1;
}

size_t Tpm2BuildFlushContext(uint8_t *Buffer, size_t Capacity, uint32_t Handle)
{
    if (!Buffer || Capacity < 14)
        return 0;
    PutBe16(Buffer + 0, TPM2_ST_NO_SESSIONS);
    PutBe32(Buffer + 2, 14);
    PutBe32(Buffer + 6, TPM2_CC_FLUSH_CONTEXT);
    PutBe32(Buffer + 10, Handle);
    return 14;
}

size_t Tpm2BuildUnsealPassword(uint8_t *Buffer, size_t Capacity, uint32_t ItemHandle,
                               const uint8_t *Auth, uint16_t AuthSize)
{
    size_t AuthArea = 4 + 2 + 1 + 2 + AuthSize;
    size_t Total = 10 + 4 + 4 + AuthArea;
    size_t Pos = 0;

    if (!Buffer || Capacity < Total || (AuthSize != 0 && !Auth))
        return 0;
    PutBe16(Buffer + Pos, TPM2_ST_SESSIONS); Pos += 2;
    PutBe32(Buffer + Pos, (uint32_t)Total); Pos += 4;
    PutBe32(Buffer + Pos, TPM2_CC_UNSEAL); Pos += 4;
    PutBe32(Buffer + Pos, ItemHandle); Pos += 4;
    PutBe32(Buffer + Pos, (uint32_t)AuthArea); Pos += 4;
    PutBe32(Buffer + Pos, TPM2_RS_PW); Pos += 4;
    PutBe16(Buffer + Pos, 0); Pos += 2; /* nonceCaller */
    Buffer[Pos++] = 0x00; /* sessionAttributes */
    PutBe16(Buffer + Pos, AuthSize); Pos += 2;
    if (AuthSize)
    {
        memcpy(Buffer + Pos, Auth, AuthSize);
        Pos += AuthSize;
    }
    return Pos;
}

int Tpm2ParseUnsealResponse(const uint8_t *Response, size_t ResponseSize,
                            uint8_t *DataOut, size_t DataCapacity, size_t *DataLenOut)
{
    TPM2_RESPONSE_HEADER Hdr;
    uint32_t ParamSize;
    uint16_t Len;

    if (!DataOut || !DataLenOut || !Tpm2ParseResponseHeader(Response, ResponseSize, &Hdr))
        return 0;
    if (Hdr.ResponseCode != TPM2_RC_SUCCESS || Hdr.Tag != TPM2_ST_SESSIONS || Hdr.Size < 16)
        return 0;
    ParamSize = GetBe32(Response + 10);
    if (ParamSize < 2 || 14 + (size_t)ParamSize > Hdr.Size)
        return 0;
    Len = GetBe16(Response + 14);
    if ((size_t)Len + 2 > ParamSize || (size_t)Len > DataCapacity)
        return 0;
    memcpy(DataOut, Response + 16, Len);
    *DataLenOut = Len;
    return 1;
}

#ifndef HOSTWDK_BUILD
#include <winioctl.h>
#include <libernt/drivers/tpm2.h>

static HANDLE OpenTpm2Device(void)
{
    return CreateFileW(L"\\\\.\\TPM2", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

BOOL Tpm2KspProbeDevice(void)
{
    HANDLE Device = OpenTpm2Device();
    TPM2_DEVICE_INFORMATION Info;
    DWORD Returned = 0;
    BOOL Ok;

    if (Device == INVALID_HANDLE_VALUE)
        return FALSE;
    memset(&Info, 0, sizeof(Info));
    Ok = DeviceIoControl(Device, IOCTL_TPM2_QUERY_INFORMATION, NULL, 0,
                         &Info, sizeof(Info), &Returned, NULL) &&
         Returned >= sizeof(Info);
    CloseHandle(Device);
    return Ok;
}

SECURITY_STATUS Tpm2KspGetRandom(BYTE *Buffer, DWORD Length)
{
    HANDLE Device;
    uint8_t Cmd[16], Resp[256];
    DWORD Returned = 0, Offset = 0;

    if (!Buffer || Length == 0)
        return NTE_INVALID_PARAMETER;
    Device = OpenTpm2Device();
    if (Device == INVALID_HANDLE_VALUE)
        return NTE_DEVICE_NOT_READY;

    while (Offset < Length)
    {
        uint16_t Chunk = (uint16_t)((Length - Offset > 32) ? 32 : (Length - Offset));
        size_t CmdLen = Tpm2BuildGetRandom(Cmd, sizeof(Cmd), Chunk);
        size_t Got = 0;

        if (!CmdLen ||
            !DeviceIoControl(Device, IOCTL_TPM2_SUBMIT_COMMAND,
                             Cmd, (DWORD)CmdLen, Resp, sizeof(Resp), &Returned, NULL) ||
            !Tpm2ParseGetRandomResponse(Resp, Returned, Buffer + Offset, Length - Offset, &Got) ||
            Got == 0)
        {
            CloseHandle(Device);
            return NTE_FAIL;
        }
        Offset += (DWORD)Got;
    }

    CloseHandle(Device);
    return ERROR_SUCCESS;
}
#endif
