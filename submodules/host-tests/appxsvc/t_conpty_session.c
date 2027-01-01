/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     ConPTY pseudoconsole session, resize, and Win32 key-to-VT100 encoder tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../sdk/lib/conutils/vt_parser.c"
#include "../../sdk/lib/conutils/conpty_session.c"

int main(void)
{
    CONPTY_SESSION Sess;
    uint8_t Out[16];
    size_t N;

    HOST_CHECK(ConPtySessionInit(&Sess, 0, 25) == 0);
    HOST_CHECK(ConPtySessionInit(&Sess, 120, 40) == 1);
    HOST_CHECK(Sess.Cols == 120U && Sess.Rows == 40U);

    Sess.Vt.CursorCol = 100U;
    Sess.Vt.CursorRow = 35U;
    HOST_CHECK(ConPtyResize(&Sess, 80, 24) == 1);
    HOST_CHECK(Sess.ResizeCount == 1U && Sess.Vt.CursorCol == 80U && Sess.Vt.CursorRow == 24U);

    /* Arrows, Home, End, Delete, F1 */
    N = ConPtyEncodeKeyInput(CONPTY_VK_UP, 0, 0, Out, sizeof(Out));
    HOST_CHECK(N == 3U && memcmp(Out, "\x1b[A", 3U) == 0);
    N = ConPtyEncodeKeyInput(CONPTY_VK_HOME, 0, 0, Out, sizeof(Out));
    HOST_CHECK(N == 3U && memcmp(Out, "\x1b[H", 3U) == 0);
    N = ConPtyEncodeKeyInput(CONPTY_VK_END, 0, 0, Out, sizeof(Out));
    HOST_CHECK(N == 3U && memcmp(Out, "\x1b[F", 3U) == 0);
    N = ConPtyEncodeKeyInput(CONPTY_VK_DELETE, 0, 0, Out, sizeof(Out));
    HOST_CHECK(N == 4U && memcmp(Out, "\x1b[3~", 4U) == 0);
    N = ConPtyEncodeKeyInput(CONPTY_VK_F1, 0, 0, Out, sizeof(Out));
    HOST_CHECK(N == 3U && memcmp(Out, "\x1bOP", 3U) == 0);

    /* Ctrl+C -> 0x03, Alt+x -> ESC 'x', UTF-8 Euro U+20AC -> E2 82 AC */
    N = ConPtyEncodeKeyInput('C', 0x03, CONPTY_MOD_LEFT_CTRL, Out, sizeof(Out));
    HOST_CHECK(N == 1U && Out[0] == 0x03U);
    N = ConPtyEncodeKeyInput('X', 'x', CONPTY_MOD_LEFT_ALT, Out, sizeof(Out));
    HOST_CHECK(N == 2U && Out[0] == 0x1BU && Out[1] == 'x');
    N = ConPtyEncodeKeyInput(0, 0x20ACU, 0, Out, sizeof(Out));
    HOST_CHECK(N == 3U && Out[0] == 0xE2U && Out[1] == 0x82U && Out[2] == 0xACU);

    HOST_CHECK_DONE();
}
