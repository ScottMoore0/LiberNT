/*
 * PROJECT:     LiberNT KernelBase
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows 11 24H2 machine attribute & bad-memory notification core logic
 */

#include <string.h>
#include "Win11Apis.h"

int KbQueryMachineTypeAttributes(uint16_t HostMachine, uint16_t QueryMachine, uint32_t *AttrsOut)
{
    uint32_t Attrs = 0U;
    if (!AttrsOut)
        return 0;

    if (QueryMachine == HostMachine)
    {
        Attrs = KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_KERNEL_ENABLED;
    }
    else if (HostMachine == KB_IMAGE_FILE_MACHINE_AMD64 && QueryMachine == KB_IMAGE_FILE_MACHINE_I386)
    {
        Attrs = KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_WOW64_CONTAINER;
    }
    else if (HostMachine == KB_IMAGE_FILE_MACHINE_ARM64 &&
             (QueryMachine == KB_IMAGE_FILE_MACHINE_I386 || QueryMachine == KB_IMAGE_FILE_MACHINE_AMD64))
    {
        Attrs = KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_WOW64_CONTAINER;
    }

    *AttrsOut = Attrs;
    return 1;
}

uint32_t KbBadMemoryRegister(KB_BAD_MEMORY_TABLE *Table, uintptr_t CallbackAddr)
{
    uint32_t i;
    if (!Table || CallbackAddr == 0U)
        return 0U;

    for (i = 0; i < KB_BAD_MEMORY_MAX_SLOTS; ++i)
    {
        if (Table->Slots[i] == 0U)
        {
            Table->Slots[i] = CallbackAddr;
            Table->ActiveCount++;
            return i + 1U;
        }
    }
    return 0U;
}

int KbBadMemoryUnregister(KB_BAD_MEMORY_TABLE *Table, uint32_t Token)
{
    uint32_t Idx;
    if (!Table || Token == 0U || Token > KB_BAD_MEMORY_MAX_SLOTS)
        return 0;

    Idx = Token - 1U;
    if (Table->Slots[Idx] == 0U)
        return 0;

    Table->Slots[Idx] = 0U;
    if (Table->ActiveCount > 0U)
        Table->ActiveCount--;
    return 1;
}
