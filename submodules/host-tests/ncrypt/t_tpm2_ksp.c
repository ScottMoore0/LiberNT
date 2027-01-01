/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify TPM 2.0 Platform Crypto Provider command builders and response parsers
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define HOSTWDK_BUILD 1
#include "dll/win32/ncrypt/tpm2_ksp.c"
#include <hostcheck.h>

int main(void)
{
    uint8_t Cmd[64], Out[64];
    size_t Len = 0, Count = 0;
    uint32_t Update = 0;

    Len = Tpm2BuildGetRandom(Cmd, sizeof(Cmd), 16);
    HOST_CHECK(Len == 12);
    HOST_CHECK(Cmd[0] == 0x80 && Cmd[1] == 0x01 && Cmd[9] == 0x7B && Cmd[11] == 16);
    HOST_CHECK(Tpm2BuildGetRandom(Cmd, 8, 16) == 0);
    HOST_CHECK(Tpm2BuildGetRandom(Cmd, sizeof(Cmd), 0) == 0);

    {
        uint8_t Resp[16] = {
            0x80, 0x01, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x04, 0xDE, 0xAD, 0xBE, 0xEF
        };
        HOST_CHECK(Tpm2ParseGetRandomResponse(Resp, sizeof(Resp), Out, sizeof(Out), &Len) == 1);
        HOST_CHECK(Len == 4 && Out[0] == 0xDE && Out[3] == 0xEF);
        Resp[9] = 0x01;
        HOST_CHECK(Tpm2ParseGetRandomResponse(Resp, sizeof(Resp), Out, sizeof(Out), &Len) == 0);
    }

    Len = Tpm2BuildPcrReadSha256(Cmd, sizeof(Cmd), (1U << 0) | (1U << 7));
    HOST_CHECK(Len == 20 && Cmd[14] == 0x00 && Cmd[15] == 0x0B && Cmd[16] == 3 && Cmd[17] == 0x81);
    {
        uint8_t Resp[64];
        memset(Resp, 0, sizeof(Resp));
        Resp[0] = 0x80; Resp[1] = 0x01; Resp[5] = 62;
        Resp[13] = 5;
        Resp[17] = 1; Resp[19] = 0x0B; Resp[20] = 3; Resp[21] = 0x01;
        Resp[27] = 1; Resp[29] = 32;
        memset(Resp + 30, 0xA5, 32);
        HOST_CHECK(Tpm2ParsePcrReadResponse(Resp, 62, &Update, Out, 2, &Count) == 1);
        HOST_CHECK(Update == 5 && Count == 1 && Out[0] == 0xA5 && Out[31] == 0xA5);
    }

    {
        const uint8_t Auth[4] = { 't', 'e', 's', 't' };
        uint8_t Resp[32];
        Len = Tpm2BuildUnsealPassword(Cmd, sizeof(Cmd), 0x80000001U, Auth, 4);
        HOST_CHECK(Len == 10 + 4 + 4 + (4 + 2 + 1 + 2 + 4));
        HOST_CHECK(Cmd[0] == 0x80 && Cmd[1] == 0x02 && Cmd[9] == 0x5E);
        memset(Resp, 0, sizeof(Resp));
        Resp[0] = 0x80; Resp[1] = 0x02; Resp[5] = 22;
        Resp[13] = 6; Resp[15] = 4;
        Resp[16] = 0x11; Resp[17] = 0x22; Resp[18] = 0x33; Resp[19] = 0x44;
        HOST_CHECK(Tpm2ParseUnsealResponse(Resp, 22, Out, sizeof(Out), &Len) == 1);
        HOST_CHECK(Len == 4 && Out[0] == 0x11 && Out[3] == 0x44);
    }

    Len = Tpm2BuildFlushContext(Cmd, sizeof(Cmd), 0x80000001U);
    HOST_CHECK(Len == 14 && Cmd[9] == 0x65 && Cmd[10] == 0x80 && Cmd[13] == 0x01);

    return HOST_CHECK_DONE();
}
