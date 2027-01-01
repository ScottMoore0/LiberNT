/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     user32 DPI scaling & TITLEBARINFOEX caption button geometry tests
 */

#include <hostcheck.h>
#include "dpi_modern_core.c"

int main(void)
{
    U32_RECT_I32 Tb = { 100, 50, 900, 82 };
    U32_RECT_I32 Btns[6];

    /* 150% DPI (144) scaling */
    HOST_CHECK(U32ScaleForDpi(32, 96U) == 32);
    HOST_CHECK(U32ScaleForDpi(32, 144U) == 48);
    HOST_CHECK(U32ScaleForDpi(32, 192U) == 64);

    /* TitleBar button layout at 144 DPI (48px wide buttons from Right=900) */
    HOST_CHECK(U32ComputeTitleBarButtonRects(&Tb, 144U, 1, 1, 0, Btns) == 1);
    HOST_CHECK(Btns[5].Left == 852 && Btns[5].Right == 900); /* Close */
    HOST_CHECK(Btns[3].Left == 804 && Btns[3].Right == 852); /* Maximize */
    HOST_CHECK(Btns[2].Left == 756 && Btns[2].Right == 804); /* Minimize */
    HOST_CHECK(Btns[4].Left == 0 && Btns[4].Right == 0);     /* No Help */

    HOST_CHECK_DONE();
}
