/*
 * PROJECT:     LiberNT Group Policy Client API (gpapi.dll)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live Registry.pol policy applier for REG_SZ, REG_DWORD, and REG_BINARY entries
 */

#include <string.h>
#include "gpapi_apply.h"

typedef struct _GP_APPLY_CTX
{
    const GP_REG_APPLY_OPS *Ops;
    void *UserCtx;
    GP_APPLY_STATS Stats;
} GP_APPLY_CTX;

int GpValidatePolValue(uint32_t RegType, const uint8_t *Data, uint32_t DataSize)
{
    if (DataSize > GP_MAX_VALUE_BYTES)
        return 0;
    if (DataSize > 0U && !Data)
        return 0;

    switch (RegType)
    {
        case GP_REG_DWORD:
            return (DataSize == 4U && Data != NULL) ? 1 : 0;
        case GP_REG_SZ:
        case GP_REG_EXPAND_SZ:
            if (DataSize < 2U || (DataSize & 1U) != 0U || !Data)
                return 0;
            /* Must end with UTF-16 NUL terminator */
            if (Data[DataSize - 2U] != 0U || Data[DataSize - 1U] != 0U)
                return 0;
            return 1;
        case GP_REG_BINARY:
            return 1;
        default:
            return 0;
    }
}

static int GpApplyCallback(const GP_POL_ENTRY *Entry, void *Context)
{
    GP_APPLY_CTX *Ctx = (GP_APPLY_CTX *)Context;
    if (!Entry || !Ctx || !Ctx->Ops)
        return 0;

    switch (Entry->Action)
    {
        case GpPolSetValue:
            if (!GpValidatePolValue(Entry->RegType, Entry->Data, Entry->DataSize))
            {
                Ctx->Stats.RejectedCount++;
                return 1;
            }
            if (!Ctx->Ops->SetValue ||
                !Ctx->Ops->SetValue(Ctx->UserCtx, Entry->KeyName, Entry->KeyChars,
                                    Entry->ValueName, Entry->ValueChars,
                                    Entry->RegType, Entry->Data, Entry->DataSize))
            {
                Ctx->Stats.RejectedCount++;
                return 1;
            }
            Ctx->Stats.SetCount++;
            return 1;

        case GpPolDeleteValue:
            if (Ctx->Ops->DeleteValue &&
                Ctx->Ops->DeleteValue(Ctx->UserCtx, Entry->KeyName, Entry->KeyChars,
                                      Entry->ValueName, Entry->ValueChars))
                Ctx->Stats.DeleteCount++;
            else
                Ctx->Stats.RejectedCount++;
            return 1;

        case GpPolDeleteAllValues:
            if (Ctx->Ops->DeleteAllValues &&
                Ctx->Ops->DeleteAllValues(Ctx->UserCtx, Entry->KeyName, Entry->KeyChars))
                Ctx->Stats.DeleteCount++;
            else
                Ctx->Stats.RejectedCount++;
            return 1;

        case GpPolCreateKeyOnly:
            if (Ctx->Ops->CreateKey &&
                Ctx->Ops->CreateKey(Ctx->UserCtx, Entry->KeyName, Entry->KeyChars))
                Ctx->Stats.CreateKeyCount++;
            else
                Ctx->Stats.RejectedCount++;
            return 1;

        default:
            Ctx->Stats.RejectedCount++;
            return 1;
    }
}

int GpApplyRegistryPolBuffer(const uint8_t *Buffer, size_t Size,
                             const GP_REG_APPLY_OPS *Ops, void *Context,
                             GP_APPLY_STATS *StatsOut)
{
    GP_APPLY_CTX Ctx;
    size_t Parsed = 0;
    int Ok;

    if (!Buffer || !Ops)
        return 0;

    memset(&Ctx, 0, sizeof(Ctx));
    Ctx.Ops = Ops;
    Ctx.UserCtx = Context;

    Ok = GpParseRegistryPol(Buffer, Size, GpApplyCallback, &Ctx, &Parsed);
    if (StatsOut)
        *StatsOut = Ctx.Stats;
    return Ok;
}
