/*
 * PROJECT:     LiberNT FrameworkUDK System (Unpackaged WinUI 3)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room Windows App SDK MRM/PRI (mrm_pri2) binary resource container parser
 */

#include <string.h>
#include "pri_parser.h"

static uint16_t PriRd16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t PriRd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int PriValidateHeader(const uint8_t *Data, size_t Size, PRI_FILE_INFO *InfoOut)
{
    uint32_t TotalSize, TocOff, SecStart;
    uint16_t NumSec;

    if (!Data || !InfoOut || Size < PRI_HEADER_SIZE)
        return 0;

    if (memcmp(Data, "mrm_pri2", PRI_MAGIC_LEN) != 0 &&
        memcmp(Data, "mrm_pri1", PRI_MAGIC_LEN) != 0 &&
        memcmp(Data, "mrm_pri0", PRI_MAGIC_LEN) != 0)
        return 0;

    TotalSize = PriRd32(Data + 12U);
    TocOff    = PriRd32(Data + 16U);
    SecStart  = PriRd32(Data + 20U);
    NumSec    = PriRd16(Data + 24U);

    if (TotalSize > Size || TotalSize < PRI_HEADER_SIZE)
        return 0;
    if (TocOff < PRI_HEADER_SIZE || SecStart < TocOff || SecStart > TotalSize)
        return 0;
    if ((uint64_t)TocOff + (uint64_t)NumSec * PRI_TOC_ENTRY_SIZE > SecStart)
        return 0;

    InfoOut->TotalFileSize = TotalSize;
    InfoOut->TocOffset = TocOff;
    InfoOut->SectionStartOffset = SecStart;
    InfoOut->NumSections = NumSec;
    return 1;
}

int PriFindSection(const uint8_t *Data, size_t Size, const PRI_FILE_INFO *Info,
                   const char *SectionId, PRI_SECTION_INFO *Out)
{
    uint16_t i;
    size_t IdLen;

    if (!Data || !Info || !SectionId || !Out || Size < Info->TotalFileSize)
        return 0;
    IdLen = strlen(SectionId);
    if (IdLen == 0U || IdLen > 16U)
        return 0;

    for (i = 0; i < Info->NumSections; ++i)
    {
        const uint8_t *Ent = Data + Info->TocOffset + (size_t)i * PRI_TOC_ENTRY_SIZE;
        uint32_t RelOff = PriRd32(Ent + 24U);
        uint32_t SecLen = PriRd32(Ent + 28U);
        uint64_t AbsOff = (uint64_t)Info->SectionStartOffset + RelOff;

        if (memcmp(Ent, SectionId, IdLen) == 0)
        {
            if (AbsOff + SecLen > Info->TotalFileSize)
                return 0;
            memcpy(Out->Identifier, Ent, 16U);
            Out->Qualifier  = PriRd32(Ent + 16U);
            Out->Flags      = PriRd32(Ent + 20U);
            Out->DataOffset = (uint32_t)AbsOff;
            Out->DataLength = SecLen;
            return 1;
        }
    }
    return 0;
}
