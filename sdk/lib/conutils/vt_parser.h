/*
 * PROJECT:     LiberNT Console Utilities (ConPTY / VT100)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     ANSI/VT100/CSI/OSC escape sequence parser for modern ConPTY terminals
 */

#ifndef LIBERNT_CONUTILS_VT_PARSER_H
#define LIBERNT_CONUTILS_VT_PARSER_H

#include <stdint.h>
#include <stddef.h>

#define VT_MAX_PARAMS 16U
#define VT_MAX_TITLE  128U

typedef enum _VT_STATE
{
    VT_STATE_GROUND = 0,
    VT_STATE_ESC,
    VT_STATE_CSI,
    VT_STATE_OSC,
    VT_STATE_OSC_ESC
} VT_STATE;

typedef struct _VT_PARSER
{
    VT_STATE State;
    uint8_t  PrivatePrefix;
    uint32_t Params[VT_MAX_PARAMS];
    uint32_t ParamCount;
    uint32_t CurParam;
    uint8_t  HasCurParam;
    uint8_t  CursorVisible;
    uint8_t  AltScreenActive;
    uint32_t CursorRow;
    uint32_t CursorCol;
    uint32_t SgrFg;
    uint32_t SgrBold;
    uint32_t PrintableChars;
    uint32_t TitleLen;
    char     Title[VT_MAX_TITLE];
} VT_PARSER;

void VtParserInit(VT_PARSER *Parser);
void VtParserFeed(VT_PARSER *Parser, const uint8_t *Data, size_t Len);

#endif /* LIBERNT_CONUTILS_VT_PARSER_H */
