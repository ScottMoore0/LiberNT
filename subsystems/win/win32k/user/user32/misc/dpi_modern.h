/*
 * PROJECT:     LiberNT User32
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Modern DPI scaling and TITLEBARINFOEX caption button layout geometry
 */

#ifndef _USER32_DPI_MODERN_H_
#define _USER32_DPI_MODERN_H_

#include <stdint.h>
#include <stddef.h>

typedef struct _U32_RECT_I32
{
    int32_t Left;
    int32_t Top;
    int32_t Right;
    int32_t Bottom;
} U32_RECT_I32;

int32_t U32ScaleForDpi(int32_t Value, uint32_t Dpi);
int U32ComputeTitleBarButtonRects(const U32_RECT_I32 *TitleBarRect,
                                  uint32_t Dpi,
                                  int HasMinBox,
                                  int HasMaxBox,
                                  int HasHelpBox,
                                  U32_RECT_I32 OutButtons[6]);

#endif /* _USER32_DPI_MODERN_H_ */
