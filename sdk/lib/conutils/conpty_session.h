/*
 * PROJECT:     LiberNT Console Utilities (ConPTY / VT100)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     ConPTY pseudoconsole session, resize state, and Win32 key-to-VT100 encoder
 */

#ifndef LIBERNT_CONUTILS_CONPTY_SESSION_H
#define LIBERNT_CONUTILS_CONPTY_SESSION_H

#include <stdint.h>
#include <stddef.h>
#include "vt_parser.h"

/* Win32 Virtual-Key constants (arch-neutral) */
#define CONPTY_VK_BACK      0x08U
#define CONPTY_VK_TAB       0x09U
#define CONPTY_VK_RETURN    0x0DU
#define CONPTY_VK_ESCAPE    0x1BU
#define CONPTY_VK_PRIOR     0x21U /* Page Up */
#define CONPTY_VK_NEXT      0x22U /* Page Down */
#define CONPTY_VK_END       0x23U
#define CONPTY_VK_HOME      0x24U
#define CONPTY_VK_LEFT      0x25U
#define CONPTY_VK_UP        0x26U
#define CONPTY_VK_RIGHT     0x27U
#define CONPTY_VK_DOWN      0x28U
#define CONPTY_VK_INSERT    0x2DU
#define CONPTY_VK_DELETE    0x2EU
#define CONPTY_VK_F1        0x70U
#define CONPTY_VK_F2        0x71U
#define CONPTY_VK_F3        0x72U
#define CONPTY_VK_F4        0x73U

/* Win32 dwControlKeyState flags */
#define CONPTY_MOD_RIGHT_ALT    0x0001U
#define CONPTY_MOD_LEFT_ALT     0x0002U
#define CONPTY_MOD_RIGHT_CTRL   0x0004U
#define CONPTY_MOD_LEFT_CTRL    0x0008U
#define CONPTY_MOD_SHIFT        0x0010U
#define CONPTY_MOD_CTRL_MASK    (CONPTY_MOD_LEFT_CTRL | CONPTY_MOD_RIGHT_CTRL)
#define CONPTY_MOD_ALT_MASK     (CONPTY_MOD_LEFT_ALT | CONPTY_MOD_RIGHT_ALT)

typedef struct _CONPTY_SESSION
{
    uint16_t Cols;
    uint16_t Rows;
    uint32_t ResizeCount;
    uint32_t Closed;
    VT_PARSER Vt;
} CONPTY_SESSION;

int ConPtySessionInit(CONPTY_SESSION *Sess, uint16_t Cols, uint16_t Rows);
int ConPtyResize(CONPTY_SESSION *Sess, uint16_t Cols, uint16_t Rows);
size_t ConPtyEncodeKeyInput(uint16_t VirtualKey, uint16_t UnicodeChar,
                            uint32_t ControlKeyState, uint8_t *OutBuf, size_t OutCap);

#endif /* LIBERNT_CONUTILS_CONPTY_SESSION_H */
