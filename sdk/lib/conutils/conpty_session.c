/*
 * PROJECT:     LiberNT Console Utilities (ConPTY / VT100)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     ConPTY pseudoconsole session, resize state, and Win32 key-to-VT100 encoder
 */

#include <string.h>
#include "conpty_session.h"

static size_t CopySeq(uint8_t *Out, size_t Cap, const char *Seq)
{
    size_t Len = strlen(Seq);
    if (Len > Cap)
        return 0;
    memcpy(Out, Seq, Len);
    return Len;
}

int ConPtySessionInit(CONPTY_SESSION *Sess, uint16_t Cols, uint16_t Rows)
{
    if (!Sess || Cols == 0U || Rows == 0U || Cols > 1000U || Rows > 1000U)
        return 0;
    memset(Sess, 0, sizeof(*Sess));
    Sess->Cols = Cols;
    Sess->Rows = Rows;
    VtParserInit(&Sess->Vt);
    return 1;
}

int ConPtyResize(CONPTY_SESSION *Sess, uint16_t Cols, uint16_t Rows)
{
    if (!Sess || Sess->Closed || Cols == 0U || Rows == 0U || Cols > 1000U || Rows > 1000U)
        return 0;
    Sess->Cols = Cols;
    Sess->Rows = Rows;
    Sess->ResizeCount++;
    if (Sess->Vt.CursorCol > Cols)
        Sess->Vt.CursorCol = Cols;
    if (Sess->Vt.CursorRow > Rows)
        Sess->Vt.CursorRow = Rows;
    return 1;
}

size_t ConPtyEncodeKeyInput(uint16_t VirtualKey, uint16_t UnicodeChar,
                            uint32_t ControlKeyState, uint8_t *OutBuf, size_t OutCap)
{
    int HasCtrl = (ControlKeyState & CONPTY_MOD_CTRL_MASK) != 0U;
    int HasAlt = (ControlKeyState & CONPTY_MOD_ALT_MASK) != 0U;

    if (!OutBuf || OutCap == 0U)
        return 0;

    switch (VirtualKey)
    {
        case CONPTY_VK_UP:     return CopySeq(OutBuf, OutCap, "\x1b[A");
        case CONPTY_VK_DOWN:   return CopySeq(OutBuf, OutCap, "\x1b[B");
        case CONPTY_VK_RIGHT:  return CopySeq(OutBuf, OutCap, "\x1b[C");
        case CONPTY_VK_LEFT:   return CopySeq(OutBuf, OutCap, "\x1b[D");
        case CONPTY_VK_HOME:   return CopySeq(OutBuf, OutCap, "\x1b[H");
        case CONPTY_VK_END:    return CopySeq(OutBuf, OutCap, "\x1b[F");
        case CONPTY_VK_INSERT: return CopySeq(OutBuf, OutCap, "\x1b[2~");
        case CONPTY_VK_DELETE: return CopySeq(OutBuf, OutCap, "\x1b[3~");
        case CONPTY_VK_PRIOR:  return CopySeq(OutBuf, OutCap, "\x1b[5~");
        case CONPTY_VK_NEXT:   return CopySeq(OutBuf, OutCap, "\x1b[6~");
        case CONPTY_VK_F1:     return CopySeq(OutBuf, OutCap, "\x1bOP");
        case CONPTY_VK_F2:     return CopySeq(OutBuf, OutCap, "\x1bOQ");
        case CONPTY_VK_F3:     return CopySeq(OutBuf, OutCap, "\x1bOR");
        case CONPTY_VK_F4:     return CopySeq(OutBuf, OutCap, "\x1bOS");
        case CONPTY_VK_RETURN:
            OutBuf[0] = '\r';
            return 1U;
        case CONPTY_VK_BACK:
            OutBuf[0] = 0x7FU;
            return 1U;
        case CONPTY_VK_TAB:
            if (ControlKeyState & CONPTY_MOD_SHIFT)
                return CopySeq(OutBuf, OutCap, "\x1b[Z");
            OutBuf[0] = '\t';
            return 1U;
        case CONPTY_VK_ESCAPE:
            OutBuf[0] = 0x1BU;
            return 1U;
        default:
            break;
    }

    /* Ctrl+A..Z -> 0x01..0x1A (e.g., Ctrl+C = 0x03) */
    if (HasCtrl && VirtualKey >= 'A' && VirtualKey <= 'Z')
    {
        uint8_t Code = (uint8_t)(VirtualKey - 'A' + 1U);
        if (HasAlt)
        {
            if (OutCap < 2U)
                return 0;
            OutBuf[0] = 0x1BU;
            OutBuf[1] = Code;
            return 2U;
        }
        OutBuf[0] = Code;
        return 1U;
    }

    if (UnicodeChar == 0U)
        return 0;

    /* Encode BMP Unicode character to UTF-8 with optional Alt ESC prefix */
    {
        size_t Pos = 0;
        if (HasAlt)
        {
            if (OutCap < 2U)
                return 0;
            OutBuf[Pos++] = 0x1BU;
        }
        if (UnicodeChar < 0x80U)
        {
            if (Pos + 1U > OutCap) return 0;
            OutBuf[Pos++] = (uint8_t)UnicodeChar;
        }
        else if (UnicodeChar < 0x800U)
        {
            if (Pos + 2U > OutCap) return 0;
            OutBuf[Pos++] = (uint8_t)(0xC0U | (UnicodeChar >> 6));
            OutBuf[Pos++] = (uint8_t)(0x80U | (UnicodeChar & 0x3FU));
        }
        else
        {
            if (Pos + 3U > OutCap) return 0;
            OutBuf[Pos++] = (uint8_t)(0xE0U | (UnicodeChar >> 12));
            OutBuf[Pos++] = (uint8_t)(0x80U | ((UnicodeChar >> 6) & 0x3FU));
            OutBuf[Pos++] = (uint8_t)(0x80U | (UnicodeChar & 0x3FU));
        }
        return Pos;
    }
}
