/*
 * PROJECT:     LiberNT NT User-Mode DLL
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Windows 10/11 persisted state location path resolver helper
 */

#include <string.h>
#include "win11_state.h"

int RtlResolvePersistedStatePath16(const uint16_t *DefaultPath,
                                   uint16_t *TargetPath,
                                   uint32_t BufferBytesIn,
                                   uint32_t *RequiredBytesOut)
{
    size_t Chars = 0;
    size_t NeededBytes;

    if (!DefaultPath || DefaultPath[0] == 0U)
        return RTL_PERSISTED_STATE_INVALID_PARAM;

    while (DefaultPath[Chars] != 0U)
    {
        Chars++;
        if (Chars > 32767U)
            return RTL_PERSISTED_STATE_INVALID_PARAM;
    }

    NeededBytes = (Chars + 1U) * sizeof(uint16_t);
    if (RequiredBytesOut)
        *RequiredBytesOut = (uint32_t)NeededBytes;

    if (!TargetPath || (size_t)BufferBytesIn < NeededBytes)
        return RTL_PERSISTED_STATE_BUFFER_TOO_SMALL;

    memcpy(TargetPath, DefaultPath, NeededBytes);
    return RTL_PERSISTED_STATE_OK;
}
