/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows App SDK MRM/PRI (mrm_pri2) binary container parser unit tests
 */

#include <hostcheck.h>
#include <string.h>
#include "../../dll/win32/microsoft.internal.frameworkudk.system/pri_parser.c"

static void Put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)(v >> 8); }
static void Put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU); p[3] = (uint8_t)(v >> 24);
}

int main(void)
{
    uint8_t Buf[128];
    PRI_FILE_INFO Info;
    PRI_SECTION_INFO Sec;

    memset(Buf, 0, sizeof(Buf));
    memcpy(Buf, "mrm_pri2", 8);
    Put32(Buf + 12, sizeof(Buf)); /* TotalFileSize */
    Put32(Buf + 16, 32);          /* TocOffset */
    Put32(Buf + 20, 64);          /* SectionStartOffset */
    Put16(Buf + 24, 1);           /* NumSections */
    memcpy(Buf + 32, "[mrm_decn_info]", 15);
    Put32(Buf + 32 + 24, 0);      /* RelOff */
    Put32(Buf + 32 + 28, 32);     /* DataLength */

    HOST_CHECK(PriValidateHeader(Buf, sizeof(Buf), &Info) == 1);
    HOST_CHECK(Info.NumSections == 1U && Info.SectionStartOffset == 64U);
    HOST_CHECK(PriFindSection(Buf, sizeof(Buf), &Info, "[mrm_decn_info]", &Sec) == 1);
    HOST_CHECK(Sec.DataOffset == 64U && Sec.DataLength == 32U);
    HOST_CHECK(PriFindSection(Buf, sizeof(Buf), &Info, "[missing]", &Sec) == 0);

    Buf[0] = 'X';
    HOST_CHECK(PriValidateHeader(Buf, sizeof(Buf), &Info) == 0);

    HOST_CHECK_DONE();
}
