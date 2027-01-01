/*
 * PROJECT:     LiberNT FrameworkUDK System (Unpackaged WinUI 3)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Clean-room Windows App SDK MRM/PRI (mrm_pri2) binary resource container parser
 */

#ifndef LIBERNT_PRI_PARSER_H
#define LIBERNT_PRI_PARSER_H

#include <stdint.h>
#include <stddef.h>

#define PRI_MAGIC_LEN       8U
#define PRI_HEADER_SIZE     32U
#define PRI_TOC_ENTRY_SIZE  32U

typedef struct _PRI_FILE_INFO
{
    uint32_t TotalFileSize;
    uint32_t TocOffset;
    uint32_t SectionStartOffset;
    uint16_t NumSections;
} PRI_FILE_INFO;

typedef struct _PRI_SECTION_INFO
{
    char     Identifier[16];
    uint32_t Qualifier;
    uint32_t Flags;
    uint32_t DataOffset;
    uint32_t DataLength;
} PRI_SECTION_INFO;

int PriValidateHeader(const uint8_t *Data, size_t Size, PRI_FILE_INFO *InfoOut);
int PriFindSection(const uint8_t *Data, size_t Size, const PRI_FILE_INFO *Info,
                   const char *SectionId, PRI_SECTION_INFO *Out);

#endif /* LIBERNT_PRI_PARSER_H */
