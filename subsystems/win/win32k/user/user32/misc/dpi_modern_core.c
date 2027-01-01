/*
 * PROJECT:     LiberNT User32
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Modern DPI scaling and TITLEBARINFOEX caption button layout geometry
 */

#include <string.h>
#include "dpi_modern.h"

int32_t U32ScaleForDpi(int32_t Value, uint32_t Dpi)
{
    int64_t Numer;
    if (Dpi == 0U)
        Dpi = 96U;
    Numer = (int64_t)Value * (int64_t)Dpi;
    if (Numer >= 0)
        return (int32_t)((Numer + 48LL) / 96LL);
    return (int32_t)((Numer - 48LL) / 96LL);
}

int U32ComputeTitleBarButtonRects(const U32_RECT_I32 *TitleBarRect,
                                  uint32_t Dpi,
                                  int HasMinBox,
                                  int HasMaxBox,
                                  int HasHelpBox,
                                  U32_RECT_I32 OutButtons[6])
{
    int32_t BtnW, CurRight;

    if (!TitleBarRect || !OutButtons || TitleBarRect->Right <= TitleBarRect->Left ||
        TitleBarRect->Bottom <= TitleBarRect->Top)
        return 0;

    memset(OutButtons, 0, sizeof(U32_RECT_I32) * 6U);
    BtnW = U32ScaleForDpi(32, Dpi);
    if (BtnW < 8)
        BtnW = 8;

    /* Index 0: full title bar */
    OutButtons[0] = *TitleBarRect;
    CurRight = TitleBarRect->Right;

    /* Index 5: Close button (always rightmost) */
    OutButtons[5].Right = CurRight;
    OutButtons[5].Left = (CurRight - BtnW > TitleBarRect->Left) ? (CurRight - BtnW) : TitleBarRect->Left;
    OutButtons[5].Top = TitleBarRect->Top;
    OutButtons[5].Bottom = TitleBarRect->Bottom;
    CurRight = OutButtons[5].Left;

    /* Index 3: Maximize button */
    if (HasMaxBox && CurRight > TitleBarRect->Left)
    {
        OutButtons[3].Right = CurRight;
        OutButtons[3].Left = (CurRight - BtnW > TitleBarRect->Left) ? (CurRight - BtnW) : TitleBarRect->Left;
        OutButtons[3].Top = TitleBarRect->Top;
        OutButtons[3].Bottom = TitleBarRect->Bottom;
        CurRight = OutButtons[3].Left;
    }

    /* Index 2: Minimize button */
    if (HasMinBox && CurRight > TitleBarRect->Left)
    {
        OutButtons[2].Right = CurRight;
        OutButtons[2].Left = (CurRight - BtnW > TitleBarRect->Left) ? (CurRight - BtnW) : TitleBarRect->Left;
        OutButtons[2].Top = TitleBarRect->Top;
        OutButtons[2].Bottom = TitleBarRect->Bottom;
        CurRight = OutButtons[2].Left;
    }

    /* Index 4: Context Help button */
    if (HasHelpBox && CurRight > TitleBarRect->Left)
    {
        OutButtons[4].Right = CurRight;
        OutButtons[4].Left = (CurRight - BtnW > TitleBarRect->Left) ? (CurRight - BtnW) : TitleBarRect->Left;
        OutButtons[4].Top = TitleBarRect->Top;
        OutButtons[4].Bottom = TitleBarRect->Bottom;
    }

    return 1;
}
