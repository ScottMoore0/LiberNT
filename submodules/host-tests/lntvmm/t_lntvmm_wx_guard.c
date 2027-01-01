/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open-standards NPT/EPT W^X kernel code page guard unit tests
 */

#include <hostcheck.h>
#include <stdlib.h>
#include <string.h>
#include "npt_ept.c"
#include "wx_guard.c"

int main(void)
{
    LNTVMM_PT_PAGE *Pool = (LNTVMM_PT_PAGE *)calloc(LNTVMM_PT_POOL_PAGES, sizeof(LNTVMM_PT_PAGE));
    LNTVMM_SLAT_CTX Slat;
    LNTVMM_WX_GUARD Guard;
    uint64_t OutHpa = 0;

    HOST_CHECK(Pool != NULL);
    LntVmmSlatInit(&Slat, Pool, 0x1000000ULL, 0);
    LntVmmWxGuardInit(&Guard);

    /* Simultaneous W+X mapping must be rejected */
    HOST_CHECK(LntVmmWxValidateMapRequest(&Guard, 0x200000ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE | LNTVMM_GPA_EXECUTE) == 0);
    HOST_CHECK(Guard.ViolationCount == 1U);

    /* Lock kernel .text code range strictly RX */
    HOST_CHECK(LntVmmWxLockCodeRegion(&Guard, &Slat, 0x400000ULL, 0x8000000ULL, 0x2000ULL) == 1);
    HOST_CHECK(LntVmmSlatTranslate(&Slat, 0x401000ULL, LNTVMM_GPA_EXECUTE, &OutHpa) == 1 && OutHpa == 0x8001000ULL);

    /* Attempting to write or remap locked .text writable must fail */
    HOST_CHECK(LntVmmWxValidateMapRequest(&Guard, 0x401000ULL, LNTVMM_GPA_READ | LNTVMM_GPA_WRITE) == 0);
    HOST_CHECK(LntVmmWxCheckPageAccess(&Guard, 0x400500ULL, LNTVMM_GPA_WRITE) == 0);
    HOST_CHECK(LntVmmWxCheckPageAccess(&Guard, 0x400500ULL, LNTVMM_GPA_EXECUTE) == 1);
    HOST_CHECK(Guard.ViolationCount == 3U);

    free(Pool);
    HOST_CHECK_DONE();
}
