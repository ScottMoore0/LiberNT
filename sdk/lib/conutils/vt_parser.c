/*
 * PROJECT:     LiberNT Console Utilities (ConPTY / VT100)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     ANSI/VT100/CSI/OSC escape sequence parser for modern ConPTY terminals
 */

#include <string.h>
#include "vt_parser.h"

void VtParserInit(VT_PARSER *Parser)
{
    if (!Parser)
        return;
    memset(Parser, 0, sizeof(*Parser));
    Parser->CursorVisible = 1U;
    Parser->CursorRow = 1U;
    Parser->CursorCol = 1U;
    Parser->SgrFg = 37U;
}

static void DispatchCsi(VT_PARSER *P, uint8_t Final)
{
    uint32_t i;
    if (P->HasCurParam && P->ParamCount < VT_MAX_PARAMS)
        P->Params[P->ParamCount++] = P->CurParam;

    if (P->PrivatePrefix == '?')
    {
        uint32_t Mode = (P->ParamCount > 0U) ? P->Params[0] : 0U;
        if (Mode == 25U)
            P->CursorVisible = (Final == 'h') ? 1U : 0U;
        else if (Mode == 1049U)
            P->AltScreenActive = (Final == 'h') ? 1U : 0U;
        return;
    }

    switch (Final)
    {
        case 'H':
        case 'f':
            P->CursorRow = (P->ParamCount >= 1U && P->Params[0] > 0U) ? P->Params[0] : 1U;
            P->CursorCol = (P->ParamCount >= 2U && P->Params[1] > 0U) ? P->Params[1] : 1U;
            break;
        case 'm':
            if (P->ParamCount == 0U)
            {
                P->SgrBold = 0U;
                P->SgrFg = 37U;
                break;
            }
            for (i = 0; i < P->ParamCount; ++i)
            {
                uint32_t v = P->Params[i];
                if (v == 0U) { P->SgrBold = 0U; P->SgrFg = 37U; }
                else if (v == 1U) P->SgrBold = 1U;
                else if (v >= 30U && v <= 37U) P->SgrFg = v;
                else if (v >= 90U && v <= 97U) P->SgrFg = v;
            }
            break;
        default:
            break;
    }
}

void VtParserFeed(VT_PARSER *P, const uint8_t *Data, size_t Len)
{
    size_t i;
    if (!P || !Data)
        return;

    for (i = 0; i < Len; ++i)
    {
        uint8_t c = Data[i];
        switch (P->State)
        {
            case VT_STATE_GROUND:
                if (c == 0x1BU)
                    P->State = VT_STATE_ESC;
                else if (c >= 0x20U && c != 0x7FU)
                    P->PrintableChars++;
                break;

            case VT_STATE_ESC:
                if (c == '[')
                {
                    P->State = VT_STATE_CSI;
                    P->PrivatePrefix = 0;
                    P->ParamCount = 0;
                    P->CurParam = 0;
                    P->HasCurParam = 0;
                }
                else if (c == ']')
                {
                    P->State = VT_STATE_OSC;
                    P->TitleLen = 0;
                    P->Title[0] = '\0';
                }
                else
                {
                    P->State = VT_STATE_GROUND;
                }
                break;

            case VT_STATE_CSI:
                if (c == '?' && P->ParamCount == 0U && !P->HasCurParam)
                {
                    P->PrivatePrefix = '?';
                }
                else if (c >= '0' && c <= '9')
                {
                    P->CurParam = P->CurParam * 10U + (uint32_t)(c - '0');
                    P->HasCurParam = 1U;
                }
                else if (c == ';')
                {
                    if (P->ParamCount < VT_MAX_PARAMS)
                        P->Params[P->ParamCount++] = P->CurParam;
                    P->CurParam = 0;
                    P->HasCurParam = 0;
                }
                else if (c >= 0x40U && c <= 0x7EU)
                {
                    DispatchCsi(P, c);
                    P->State = VT_STATE_GROUND;
                }
                else
                {
                    P->State = VT_STATE_GROUND;
                }
                break;

            case VT_STATE_OSC:
                if (c == 0x07U)
                {
                    P->State = VT_STATE_GROUND;
                }
                else if (c == 0x1BU)
                {
                    P->State = VT_STATE_OSC_ESC;
                }
                else if (P->TitleLen + 1U < VT_MAX_TITLE)
                {
                    P->Title[P->TitleLen++] = (char)c;
                    P->Title[P->TitleLen] = '\0';
                }
                break;

            case VT_STATE_OSC_ESC:
                P->State = VT_STATE_GROUND;
                break;
        }
    }
}
