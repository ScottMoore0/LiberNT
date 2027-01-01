/*
 * PROJECT:     LiberNT Group Policy Client API (gpapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     MS-GPREG PReg (Registry.pol v1) parser and local/Samba AD SYSVOL policy engine
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _LIBERNT_GPAPI_H_
#define _LIBERNT_GPAPI_H_

#include <stdint.h>
#include <stddef.h>

#define GP_PREG_SIGNATURE   0x67655250U /* "PReg" */
#define GP_PREG_VERSION     1U

typedef enum _GP_POL_ACTION
{
    GpPolSetValue = 0,
    GpPolDeleteValue,
    GpPolDeleteAllValues,
    GpPolDeleteKeys,
    GpPolCreateKeyOnly
} GP_POL_ACTION;

typedef struct _GP_POL_ENTRY
{
    const uint16_t *KeyName;
    size_t KeyChars;
    const uint16_t *ValueName;
    size_t ValueChars;
    uint32_t RegType;
    uint32_t DataSize;
    const uint8_t *Data;
    GP_POL_ACTION Action;
} GP_POL_ENTRY;

typedef int (*GP_POL_CALLBACK)(const GP_POL_ENTRY *Entry, void *Context);

int GpParseRegistryPol(const uint8_t *Buffer, size_t Size, GP_POL_CALLBACK Callback, void *Context, size_t *CountOut);

#endif /* _LIBERNT_GPAPI_H_ */
