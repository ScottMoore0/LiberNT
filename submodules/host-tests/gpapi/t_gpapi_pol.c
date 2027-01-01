/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify MS-GPREG Registry.pol v1 parsing, action classification, and bounds checks
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dll/win32/gpapi/polparse.c"
#include <hostcheck.h>

typedef struct _TEST_CAP { size_t Seen; GP_POL_ACTION Actions[4]; uint32_t Types[4]; uint32_t DwordVal; } TEST_CAP;

static int OnEntry(const GP_POL_ENTRY *E, void *Ctx)
{
    TEST_CAP *Cap = (TEST_CAP *)Ctx;
    if (Cap->Seen < 4)
    {
        Cap->Actions[Cap->Seen] = E->Action;
        Cap->Types[Cap->Seen] = E->RegType;
        if (E->RegType == 4 && E->DataSize == 4)
            Cap->DwordVal = ReadLe32(E->Data);
    }
    ++Cap->Seen;
    return 1;
}

static size_t AppendLe16(uint8_t *b, size_t p, uint16_t v) { b[p]=(uint8_t)v; b[p+1]=(uint8_t)(v>>8); return p+2; }
static size_t AppendLe32(uint8_t *b, size_t p, uint32_t v) { b[p]=(uint8_t)v; b[p+1]=(uint8_t)(v>>8); b[p+2]=(uint8_t)(v>>16); b[p+3]=(uint8_t)(v>>24); return p+4; }
static size_t AppendWStrZ(uint8_t *b, size_t p, const char *s)
{
    while (*s) p = AppendLe16(b, p, (uint8_t)*s++);
    return AppendLe16(b, p, 0);
}

static size_t AppendPolEntry(uint8_t *b, size_t p, const char *key, const char *val, uint32_t type, const uint8_t *data, uint32_t dlen)
{
    p = AppendLe16(b, p, '[');
    p = AppendWStrZ(b, p, key);
    p = AppendLe16(b, p, ';');
    p = AppendWStrZ(b, p, val);
    p = AppendLe16(b, p, ';');
    p = AppendLe32(b, p, type);
    p = AppendLe16(b, p, ';');
    p = AppendLe32(b, p, dlen);
    p = AppendLe16(b, p, ';');
    if (dlen) { memcpy(b + p, data, dlen); p += dlen; }
    p = AppendLe16(b, p, ']');
    return p;
}

int main(void)
{
    uint8_t Buf[512];
    size_t Pos = 0, Count = 0;
    uint8_t One[4] = { 1, 0, 0, 0 };
    TEST_CAP Cap;

    Pos = AppendLe32(Buf, Pos, GP_PREG_SIGNATURE);
    Pos = AppendLe32(Buf, Pos, GP_PREG_VERSION);
    Pos = AppendPolEntry(Buf, Pos, "Software\\Policies\\LiberNT", "EnforceCI", 4, One, 4);
    Pos = AppendPolEntry(Buf, Pos, "Software\\Policies\\LiberNT", "**del.LegacyFlag", 1, NULL, 0);
    Pos = AppendPolEntry(Buf, Pos, "Software\\Policies\\LiberNT", "**delvals.", 1, NULL, 0);

    memset(&Cap, 0, sizeof(Cap));
    HOST_CHECK(GpParseRegistryPol(Buf, Pos, OnEntry, &Cap, &Count) == 1);
    HOST_CHECK(Count == 3 && Cap.Seen == 3);
    HOST_CHECK(Cap.Actions[0] == GpPolSetValue && Cap.Types[0] == 4 && Cap.DwordVal == 1);
    HOST_CHECK(Cap.Actions[1] == GpPolDeleteValue);
    HOST_CHECK(Cap.Actions[2] == GpPolDeleteAllValues);

    /* Reject truncated stream and bad signature */
    HOST_CHECK(GpParseRegistryPol(Buf, Pos - 2, NULL, NULL, &Count) == 0);
    Buf[0] = 'X';
    HOST_CHECK(GpParseRegistryPol(Buf, Pos, NULL, NULL, &Count) == 0);
    return HOST_CHECK_DONE();
}
