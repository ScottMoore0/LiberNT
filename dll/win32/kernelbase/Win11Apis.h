/*
 * PROJECT:     LiberNT KernelBase
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows 11 24H2 machine attribute & bad-memory notification core logic
 */

#ifndef _KERNELBASE_WIN11_APIS_H_
#define _KERNELBASE_WIN11_APIS_H_

#include <stdint.h>
#include <stddef.h>

#define KB_IMAGE_FILE_MACHINE_I386   0x014CU
#define KB_IMAGE_FILE_MACHINE_AMD64  0x8664U
#define KB_IMAGE_FILE_MACHINE_ARM64  0xAA64U

#define KB_MACHINE_ATTR_USER_ENABLED     0x00000001U
#define KB_MACHINE_ATTR_KERNEL_ENABLED   0x00000002U
#define KB_MACHINE_ATTR_WOW64_CONTAINER  0x00000004U

#define KB_BAD_MEMORY_MAX_SLOTS          32U

typedef struct _KB_BAD_MEMORY_TABLE
{
    uintptr_t Slots[KB_BAD_MEMORY_MAX_SLOTS];
    uint32_t ActiveCount;
} KB_BAD_MEMORY_TABLE;

int KbQueryMachineTypeAttributes(uint16_t HostMachine, uint16_t QueryMachine, uint32_t *AttrsOut);
uint32_t KbBadMemoryRegister(KB_BAD_MEMORY_TABLE *Table, uintptr_t CallbackAddr);
int KbBadMemoryUnregister(KB_BAD_MEMORY_TABLE *Table, uint32_t Token);

#endif /* _KERNELBASE_WIN11_APIS_H_ */
