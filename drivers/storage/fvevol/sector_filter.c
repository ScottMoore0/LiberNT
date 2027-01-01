/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live IRP_MJ_READ/IRP_MJ_WRITE multi-sector XTS-256 pipeline & metadata protection
 */

#include <string.h>
#include "sector_filter.h"

int FveFilterVolumeInit(FVEVOL_FILTER_VOLUME *Vol, const FVEVOL_HEADER *Header)
{
    if (!Vol || !Header)
        return FVEVOL_IO_ERR_INVALID_PARAM;
    if (memcmp(Header->Magic, FVEVOL_MAGIC, 8U) != 0 ||
        Header->SectorSize < 512U || (Header->SectorSize & (Header->SectorSize - 1U)) != 0U ||
        Header->DataStartSector == 0U || Header->DataStartSector >= Header->VolumeSectors)
        return FVEVOL_IO_ERR_INVALID_PARAM;

    memset(Vol, 0, sizeof(*Vol));
    Vol->State = FVEVOL_STATE_LOCKED;
    Vol->SectorSize = Header->SectorSize;
    Vol->DataStartSector = Header->DataStartSector;
    Vol->VolumeSectors = Header->VolumeSectors;
    return FVEVOL_IO_OK;
}

int FveFilterVolumeUnlock(FVEVOL_FILTER_VOLUME *Vol, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES])
{
    if (!Vol || !MasterKey)
        return FVEVOL_IO_ERR_INVALID_PARAM;
    FveXts256Init(&Vol->XtsCtx, MasterKey);
    Vol->State = FVEVOL_STATE_UNLOCKED;
    return FVEVOL_IO_OK;
}

void FveFilterVolumeLock(FVEVOL_FILTER_VOLUME *Vol)
{
    volatile uint8_t *P;
    size_t i;
    if (!Vol)
        return;
    P = (volatile uint8_t *)&Vol->XtsCtx;
    for (i = 0; i < sizeof(Vol->XtsCtx); ++i)
        P[i] = 0U;
    Vol->State = FVEVOL_STATE_LOCKED;
}

static int FveFilterValidateRange(const FVEVOL_FILTER_VOLUME *Vol, uint64_t ByteOffset,
                                  size_t Length, uint64_t *StartSecOut, uint64_t *SecCountOut)
{
    uint64_t StartSec, SecCount;

    if (!Vol || Vol->SectorSize == 0U || Length == 0U)
        return FVEVOL_IO_ERR_INVALID_PARAM;
    if ((ByteOffset % Vol->SectorSize) != 0ULL || (Length % Vol->SectorSize) != 0U)
        return FVEVOL_IO_ERR_UNALIGNED;

    StartSec = ByteOffset / Vol->SectorSize;
    SecCount = (uint64_t)(Length / Vol->SectorSize);
    if (StartSec > Vol->VolumeSectors || SecCount > Vol->VolumeSectors - StartSec)
        return FVEVOL_IO_ERR_OUT_OF_RANGE;

    *StartSecOut = StartSec;
    *SecCountOut = SecCount;
    return FVEVOL_IO_OK;
}

int FveFilterProcessWriteIrp(const FVEVOL_FILTER_VOLUME *Vol, uint64_t ByteOffset,
                             const uint8_t *PlainBuf, uint8_t *CipherBuf, size_t Length)
{
    uint64_t StartSec = 0, SecCount = 0, i;
    int Rc;

    if (!PlainBuf || !CipherBuf)
        return FVEVOL_IO_ERR_INVALID_PARAM;
    Rc = FveFilterValidateRange(Vol, ByteOffset, Length, &StartSec, &SecCount);
    if (Rc != FVEVOL_IO_OK)
        return Rc;

    /* Protect header/metadata region from raw overwrites */
    if (StartSec < Vol->DataStartSector)
        return FVEVOL_IO_ERR_METADATA_PROTECT;

    if (Vol->State == FVEVOL_STATE_LOCKED)
        return FVEVOL_IO_ERR_LOCKED;
    if (Vol->State == FVEVOL_STATE_UNENCRYPTED)
    {
        if (CipherBuf != PlainBuf)
            memcpy(CipherBuf, PlainBuf, Length);
        return FVEVOL_IO_OK;
    }

    for (i = 0; i < SecCount; ++i)
    {
        size_t Off = (size_t)(i * Vol->SectorSize);
        if (!FveXts256CryptSector(&Vol->XtsCtx, StartSec + i,
                                  PlainBuf + Off, CipherBuf + Off, Vol->SectorSize, 1))
            return FVEVOL_IO_ERR_INVALID_PARAM;
    }
    return FVEVOL_IO_OK;
}

int FveFilterProcessReadIrp(const FVEVOL_FILTER_VOLUME *Vol, uint64_t ByteOffset,
                            const uint8_t *CipherBuf, uint8_t *PlainBuf, size_t Length)
{
    uint64_t StartSec = 0, SecCount = 0, i;
    int Rc;

    if (!CipherBuf || !PlainBuf)
        return FVEVOL_IO_ERR_INVALID_PARAM;
    Rc = FveFilterValidateRange(Vol, ByteOffset, Length, &StartSec, &SecCount);
    if (Rc != FVEVOL_IO_OK)
        return Rc;

    if (StartSec < Vol->DataStartSector)
    {
        /* Metadata sectors are stored unencrypted; disallow spanning into data region */
        if (StartSec + SecCount > Vol->DataStartSector)
            return FVEVOL_IO_ERR_METADATA_PROTECT;
        if (PlainBuf != CipherBuf)
            memcpy(PlainBuf, CipherBuf, Length);
        return FVEVOL_IO_OK;
    }

    if (Vol->State == FVEVOL_STATE_LOCKED)
        return FVEVOL_IO_ERR_LOCKED;
    if (Vol->State == FVEVOL_STATE_UNENCRYPTED)
    {
        if (PlainBuf != CipherBuf)
            memcpy(PlainBuf, CipherBuf, Length);
        return FVEVOL_IO_OK;
    }

    for (i = 0; i < SecCount; ++i)
    {
        size_t Off = (size_t)(i * Vol->SectorSize);
        if (!FveXts256CryptSector(&Vol->XtsCtx, StartSec + i,
                                  CipherBuf + Off, PlainBuf + Off, Vol->SectorSize, 0))
            return FVEVOL_IO_ERR_INVALID_PARAM;
    }
    return FVEVOL_IO_OK;
}
