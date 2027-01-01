/*
 * PROJECT:     LiberNT NT User-Mode DLL
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Clean-room Windows 10/11 persisted state location path resolver helper
 */

#ifndef _NTDLL_WIN11_STATE_H_
#define _NTDLL_WIN11_STATE_H_

#include <stdint.h>
#include <stddef.h>

#define RTL_PERSISTED_STATE_OK              0
#define RTL_PERSISTED_STATE_INVALID_PARAM   -1
#define RTL_PERSISTED_STATE_BUFFER_TOO_SMALL -2

int RtlResolvePersistedStatePath16(const uint16_t *DefaultPath,
                                   uint16_t *TargetPath,
                                   uint32_t BufferBytesIn,
                                   uint32_t *RequiredBytesOut);

#endif /* _NTDLL_WIN11_STATE_H_ */
