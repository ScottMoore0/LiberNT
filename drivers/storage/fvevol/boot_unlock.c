/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     UEFI pre-boot FVE volume unlock, TPM 2.0 Unseal framing, and XTS sector pipeline
 */

#include <string.h>
#include "fvevol.h"

/* TCG TPM 2.0 Part 3 TPM2_Unseal command header (tag=0x8002, cc=0x0000015E) */
size_t FveBuildTpm2UnsealCmd(uint32_t ObjectHandle, const uint8_t AuthHmac[32],
                             uint8_t *OutBuf, size_t OutCap)
{
    size_t Pos = 0;
    uint32_t TotalLen = 10U + 4U + 4U + 9U + 32U;

    if (!OutBuf || OutCap < TotalLen)
        return 0;

    /* TPM_ST_SESSIONS (0x8002) */
    OutBuf[Pos++] = 0x80U; OutBuf[Pos++] = 0x02U;
    /* commandSize (big-endian) */
    OutBuf[Pos++] = (uint8_t)(TotalLen >> 24);
    OutBuf[Pos++] = (uint8_t)(TotalLen >> 16);
    OutBuf[Pos++] = (uint8_t)(TotalLen >> 8);
    OutBuf[Pos++] = (uint8_t)(TotalLen & 0xFFU);
    /* TPM_CC_Unseal = 0x0000015E */
    OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x01U; OutBuf[Pos++] = 0x5EU;
    /* itemHandle */
    OutBuf[Pos++] = (uint8_t)(ObjectHandle >> 24);
    OutBuf[Pos++] = (uint8_t)(ObjectHandle >> 16);
    OutBuf[Pos++] = (uint8_t)(ObjectHandle >> 8);
    OutBuf[Pos++] = (uint8_t)(ObjectHandle & 0xFFU);
    /* authorizationSize = 9 + 32 = 41 */
    OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 41U;
    /* TPM_RS_PW (0x40000009), nonce=0, sessionAttributes=0, hmacSize=32 */
    OutBuf[Pos++] = 0x40U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x09U;
    OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 0x00U;
    OutBuf[Pos++] = 0x00U; OutBuf[Pos++] = 32U;
    if (AuthHmac)
        memcpy(OutBuf + Pos, AuthHmac, 32U);
    else
        memset(OutBuf + Pos, 0, 32U);
    Pos += 32U;
    return Pos;
}

int FveBootUnlockToHandoff(const FVEVOL_HEADER *Header,
                           const uint8_t *Passphrase, size_t PassLen,
                           uint32_t PcrMask,
                           FVEVOL_BOOT_HANDOFF *HandoffOut)
{
    uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES];
    int Ok;

    if (!Header || !Passphrase || PassLen == 0U || !HandoffOut)
        return 0;

    if (!FveHeaderUnlockWithPassphrase(Header, Passphrase, PassLen, MasterKey))
        return 0;

    Ok = FveBootHandoffSeal(HandoffOut, Header->VolumeGuid, PcrMask, MasterKey);
    memset(MasterKey, 0, sizeof(MasterKey));
    return Ok;
}
