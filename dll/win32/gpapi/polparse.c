/*
 * PROJECT:     LiberNT Group Policy Client API (gpapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     MS-GPREG PReg (Registry.pol v1) binary stream parser
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "gpapi.h"

static uint16_t ReadLe16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t ReadLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int StartsWithAscii16(const uint16_t *Str, size_t Chars, const char *Prefix)
{
    size_t i = 0;
    while (Prefix[i])
    {
        if (i >= Chars)
            return 0;
        uint16_t ch = Str[i];
        if (ch >= 'A' && ch <= 'Z')
            ch = (uint16_t)(ch + ('a' - 'A'));
        if (ch != (uint8_t)Prefix[i])
            return 0;
        ++i;
    }
    return 1;
}

static GP_POL_ACTION ClassifyAction(const uint16_t *ValueName, size_t ValueChars)
{
    if (ValueChars == 0)
        return GpPolCreateKeyOnly;
    if (StartsWithAscii16(ValueName, ValueChars, "**delvals."))
        return GpPolDeleteAllValues;
    if (StartsWithAscii16(ValueName, ValueChars, "**deletekeys"))
        return GpPolDeleteKeys;
    if (StartsWithAscii16(ValueName, ValueChars, "**del."))
        return GpPolDeleteValue;
    return GpPolSetValue;
}

static int ReadUtf16Z(const uint8_t *Buf, size_t Size, size_t *Pos, const uint16_t **StartOut, size_t *CharsOut)
{
    size_t Start = *Pos;
    size_t Chars = 0;

    while (*Pos + 2 <= Size)
    {
        uint16_t ch = ReadLe16(Buf + *Pos);
        *Pos += 2;
        if (ch == 0)
        {
            *StartOut = (const uint16_t *)(Buf + Start);
            *CharsOut = Chars;
            return 1;
        }
        ++Chars;
    }
    return 0;
}

int GpParseRegistryPol(const uint8_t *Buffer, size_t Size, GP_POL_CALLBACK Callback, void *Context, size_t *CountOut)
{
    size_t Pos = 8, Count = 0;

    if (!Buffer || Size < 8)
        return 0;
    if (ReadLe32(Buffer) != GP_PREG_SIGNATURE || ReadLe32(Buffer + 4) != GP_PREG_VERSION)
        return 0;

    while (Pos < Size)
    {
        GP_POL_ENTRY Entry;

        if (Pos + 2 > Size || ReadLe16(Buffer + Pos) != (uint16_t)'[')
            return 0;
        Pos += 2;

        memset(&Entry, 0, sizeof(Entry));
        if (!ReadUtf16Z(Buffer, Size, &Pos, &Entry.KeyName, &Entry.KeyChars))
            return 0;
        if (Pos + 2 > Size || ReadLe16(Buffer + Pos) != (uint16_t)';')
            return 0;
        Pos += 2;

        if (!ReadUtf16Z(Buffer, Size, &Pos, &Entry.ValueName, &Entry.ValueChars))
            return 0;
        if (Pos + 2 > Size || ReadLe16(Buffer + Pos) != (uint16_t)';')
            return 0;
        Pos += 2;

        if (Pos + 6 > Size)
            return 0;
        Entry.RegType = ReadLe32(Buffer + Pos);
        Pos += 4;
        if (ReadLe16(Buffer + Pos) != (uint16_t)';')
            return 0;
        Pos += 2;

        if (Pos + 6 > Size)
            return 0;
        Entry.DataSize = ReadLe32(Buffer + Pos);
        Pos += 4;
        if (ReadLe16(Buffer + Pos) != (uint16_t)';')
            return 0;
        Pos += 2;

        if (Entry.DataSize > Size - Pos)
            return 0;
        Entry.Data = Buffer + Pos;
        Pos += Entry.DataSize;

        if (Pos + 2 > Size || ReadLe16(Buffer + Pos) != (uint16_t)']')
            return 0;
        Pos += 2;

        Entry.Action = ClassifyAction(Entry.ValueName, Entry.ValueChars);
        if (Callback && !Callback(&Entry, Context))
            return 0;
        ++Count;
    }

    if (CountOut)
        *CountOut = Count;
    return 1;
}
