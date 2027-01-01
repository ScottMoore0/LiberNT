/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     kernelbase Windows 11 24H2 machine attributes & bad-memory notification tests
 */

#include <hostcheck.h>
#include <string.h>
#include "Win11Apis.c"

int main(void)
{
    uint32_t Attrs = 0;
    KB_BAD_MEMORY_TABLE Table;
    uint32_t T1, T2;

    HOST_CHECK(KbQueryMachineTypeAttributes(KB_IMAGE_FILE_MACHINE_AMD64, KB_IMAGE_FILE_MACHINE_AMD64, &Attrs) == 1);
    HOST_CHECK(Attrs == (KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_KERNEL_ENABLED));

    HOST_CHECK(KbQueryMachineTypeAttributes(KB_IMAGE_FILE_MACHINE_AMD64, KB_IMAGE_FILE_MACHINE_I386, &Attrs) == 1);
    HOST_CHECK(Attrs == (KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_WOW64_CONTAINER));

    HOST_CHECK(KbQueryMachineTypeAttributes(KB_IMAGE_FILE_MACHINE_AMD64, KB_IMAGE_FILE_MACHINE_ARM64, &Attrs) == 1);
    HOST_CHECK(Attrs == 0U);

    HOST_CHECK(KbQueryMachineTypeAttributes(KB_IMAGE_FILE_MACHINE_ARM64, KB_IMAGE_FILE_MACHINE_AMD64, &Attrs) == 1);
    HOST_CHECK(Attrs == (KB_MACHINE_ATTR_USER_ENABLED | KB_MACHINE_ATTR_WOW64_CONTAINER));

    memset(&Table, 0, sizeof(Table));
    HOST_CHECK(KbBadMemoryRegister(&Table, 0U) == 0U);
    T1 = KbBadMemoryRegister(&Table, (uintptr_t)0x1000U);
    T2 = KbBadMemoryRegister(&Table, (uintptr_t)0x2000U);
    HOST_CHECK(T1 != 0U && T2 != 0U && T1 != T2 && Table.ActiveCount == 2U);
    HOST_CHECK(KbBadMemoryUnregister(&Table, T1) == 1 && Table.ActiveCount == 1U);
    HOST_CHECK(KbBadMemoryUnregister(&Table, T1) == 0);
    HOST_CHECK(KbBadMemoryUnregister(&Table, T2) == 1 && Table.ActiveCount == 0U);

    HOST_CHECK_DONE();
}
