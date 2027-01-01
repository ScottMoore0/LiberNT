/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live IRP_MJ_READ/IRP_MJ_WRITE multi-sector XTS-256 pipeline & metadata protection
 */

#ifndef _FVEVOL_SECTOR_FILTER_H_
#define _FVEVOL_SECTOR_FILTER_H_

#include <stdint.h>
#include <stddef.h>
#include "fvevol.h"

#define FVEVOL_IO_OK                    0
#define FVEVOL_IO_ERR_INVALID_PARAM     -1
#define FVEVOL_IO_ERR_UNALIGNED         -2
#define FVEVOL_IO_ERR_OUT_OF_RANGE      -3
#define FVEVOL_IO_ERR_LOCKED            -4
#define FVEVOL_IO_ERR_METADATA_PROTECT  -5

typedef struct _FVEVOL_FILTER_VOLUME
{
    uint32_t State;
    uint32_t SectorSize;
    uint64_t DataStartSector;
    uint64_t VolumeSectors;
    FVE_XTS256_CTX XtsCtx;
} FVEVOL_FILTER_VOLUME;

int FveFilterVolumeInit(FVEVOL_FILTER_VOLUME *Vol, const FVEVOL_HEADER *Header);
int FveFilterVolumeUnlock(FVEVOL_FILTER_VOLUME *Vol, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES]);
void FveFilterVolumeLock(FVEVOL_FILTER_VOLUME *Vol);
int FveFilterProcessWriteIrp(const FVEVOL_FILTER_VOLUME *Vol, uint64_t ByteOffset,
                             const uint8_t *PlainBuf, uint8_t *CipherBuf, size_t Length);
int FveFilterProcessReadIrp(const FVEVOL_FILTER_VOLUME *Vol, uint64_t ByteOffset,
                            const uint8_t *CipherBuf, uint8_t *PlainBuf, size_t Length);

#endif /* _FVEVOL_SECTOR_FILTER_H_ */
