/*
 * PROJECT:     LiberNT New Cryptographic Library (ncrypt.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Hardware TPM 2.0 Platform Crypto Provider command framing & device transport
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _NCRYPT_TPM2_KSP_H_
#define _NCRYPT_TPM2_KSP_H_

#include <stdint.h>
#include <stddef.h>

#define TPM2_ST_NO_SESSIONS        0x8001U
#define TPM2_ST_SESSIONS           0x8002U

#define TPM2_CC_GET_RANDOM         0x0000017BU
#define TPM2_CC_PCR_READ           0x0000017EU
#define TPM2_CC_CREATE_PRIMARY     0x00000131U
#define TPM2_CC_CREATE             0x00000153U
#define TPM2_CC_LOAD               0x00000157U
#define TPM2_CC_UNSEAL             0x0000015EU
#define TPM2_CC_SIGN               0x0000015DU
#define TPM2_CC_FLUSH_CONTEXT      0x00000165U

#define TPM2_ALG_SHA256            0x000BU
#define TPM2_ALG_RSA               0x0001U
#define TPM2_ALG_KEYEDHASH         0x0008U
#define TPM2_ALG_NULL              0x0010U
#define TPM2_RH_OWNER              0x40000001U
#define TPM2_RS_PW                 0x40000009U

#define TPM2_RC_SUCCESS            0x00000000U

typedef struct _TPM2_RESPONSE_HEADER
{
    uint16_t Tag;
    uint32_t Size;
    uint32_t ResponseCode;
} TPM2_RESPONSE_HEADER;

size_t Tpm2BuildGetRandom(uint8_t *Buffer, size_t Capacity, uint16_t BytesRequested);
int Tpm2ParseGetRandomResponse(const uint8_t *Response, size_t ResponseSize,
                               uint8_t *RandomOut, size_t RandomCapacity, size_t *RandomLenOut);

size_t Tpm2BuildPcrReadSha256(uint8_t *Buffer, size_t Capacity, uint32_t PcrMask);
int Tpm2ParsePcrReadResponse(const uint8_t *Response, size_t ResponseSize,
                             uint32_t *UpdateCounterOut, uint8_t *DigestsOut,
                             size_t MaxDigests, size_t *DigestCountOut);

size_t Tpm2BuildFlushContext(uint8_t *Buffer, size_t Capacity, uint32_t Handle);
size_t Tpm2BuildUnsealPassword(uint8_t *Buffer, size_t Capacity, uint32_t ItemHandle,
                               const uint8_t *Auth, uint16_t AuthSize);
int Tpm2ParseUnsealResponse(const uint8_t *Response, size_t ResponseSize,
                            uint8_t *DataOut, size_t DataCapacity, size_t *DataLenOut);

int Tpm2ParseResponseHeader(const uint8_t *Response, size_t ResponseSize, TPM2_RESPONSE_HEADER *Header);

#ifndef HOSTWDK_BUILD
#include <windows.h>
BOOL Tpm2KspProbeDevice(void);
SECURITY_STATUS Tpm2KspGetRandom(BYTE *Buffer, DWORD Length);
#endif

#endif /* _NCRYPT_TPM2_KSP_H_ */
