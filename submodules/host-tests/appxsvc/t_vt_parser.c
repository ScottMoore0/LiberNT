/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     ConPTY ANSI/VT100/CSI/OSC escape sequence parser unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../sdk/lib/conutils/vt_parser.c"

int main(void)
{
    VT_PARSER P;
    const char *Seq = "\x1b]2;LiberNT Terminal\x07\x1b[?1049h\x1b[?25l\x1b[12;34H\x1b[1;32mHello";

    VtParserInit(&P);
    VtParserFeed(&P, (const uint8_t *)Seq, strlen(Seq));
    HOST_CHECK(strcmp(P.Title, "2;LiberNT Terminal") == 0);
    HOST_CHECK(P.AltScreenActive == 1U);
    HOST_CHECK(P.CursorVisible == 0U);
    HOST_CHECK(P.CursorRow == 12U && P.CursorCol == 34U);
    HOST_CHECK(P.SgrBold == 1U && P.SgrFg == 32U);
    HOST_CHECK(P.PrintableChars == 5U);

    VtParserFeed(&P, (const uint8_t *)"\x1b[0m\x1b[?25h\x1b[?1049l", 18);
    HOST_CHECK(P.SgrBold == 0U && P.SgrFg == 37U);
    HOST_CHECK(P.CursorVisible == 1U && P.AltScreenActive == 0U);

    HOST_CHECK_DONE();
}
