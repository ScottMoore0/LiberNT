/*
 * PROJECT:     LiberNT Group Policy Client API (gpapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live Registry.pol policy applier for REG_SZ, REG_DWORD, and REG_BINARY entries
 */

#ifndef _LIBERNT_GPAPI_APPLY_H_
#define _LIBERNT_GPAPI_APPLY_H_

#include <stdint.h>
#include <stddef.h>
#include "gpapi.h"

#define GP_REG_SZ           1U
#define GP_REG_EXPAND_SZ    2U
#define GP_REG_BINARY       3U
#define GP_REG_DWORD        4U
#define GP_MAX_VALUE_BYTES  65536U

typedef struct _GP_REG_APPLY_OPS
{
    int (*SetValue)(void *Ctx, const uint16_t *Key, size_t KeyChars,
                    const uint16_t *ValName, size_t ValChars,
                    uint32_t RegType, const uint8_t *Data, uint32_t DataSize);
    int (*DeleteValue)(void *Ctx, const uint16_t *Key, size_t KeyChars,
                       const uint16_t *ValName, size_t ValChars);
    int (*DeleteAllValues)(void *Ctx, const uint16_t *Key, size_t KeyChars);
    int (*CreateKey)(void *Ctx, const uint16_t *Key, size_t KeyChars);
} GP_REG_APPLY_OPS;

typedef struct _GP_APPLY_STATS
{
    uint32_t SetCount;
    uint32_t DeleteCount;
    uint32_t CreateKeyCount;
    uint32_t RejectedCount;
} GP_APPLY_STATS;

int GpValidatePolValue(uint32_t RegType, const uint8_t *Data, uint32_t DataSize);
int GpApplyRegistryPolBuffer(const uint8_t *Buffer, size_t Size,
                             const GP_REG_APPLY_OPS *Ops, void *Context,
                             GP_APPLY_STATS *StatsOut);

#endif /* _LIBERNT_GPAPI_APPLY_H_ */
