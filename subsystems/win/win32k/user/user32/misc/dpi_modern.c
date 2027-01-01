/*
 * PROJECT:     LiberNT User32
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Exported GetSystemDpiForProcess and GetTitleBarInfoEx APIs
 */

#include <windows.h>
#include "dpi_modern.h"

typedef struct _U32_TITLEBARINFOEX
{
    DWORD cbSize;
    RECT rcTitleBar;
    DWORD rgstate[CCHILDREN_TITLEBAR + 1];
    RECT rgrect[CCHILDREN_TITLEBAR + 1];
} U32_TITLEBARINFOEX;

UINT WINAPI
GetSystemDpiForProcess(
    _In_opt_ HANDLE hProcess)
{
    DWORD ExitCode = 0;
    if (hProcess != NULL && hProcess != GetCurrentProcess())
    {
        if (!GetExitCodeProcess(hProcess, &ExitCode))
        {
            SetLastError(ERROR_INVALID_HANDLE);
            return 0U;
        }
    }
    return GetDpiForSystem();
}

BOOL WINAPI
GetTitleBarInfoEx(
    _In_ HWND hwnd,
    _Inout_ PVOID ptiRaw)
{
    U32_TITLEBARINFOEX *pti = (U32_TITLEBARINFOEX *)ptiRaw;
    TITLEBARINFO Tbi;
    LONG_PTR Style;
    UINT Dpi;
    U32_RECT_I32 TbRect, OutRects[6];
    int i;

    BOOL WINAPI NtUserGetTitleBarInfo(HWND hwnd, PTITLEBARINFO pti);

    if (!pti || pti->cbSize != sizeof(U32_TITLEBARINFOEX))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Tbi.cbSize = sizeof(Tbi);
    if (!NtUserGetTitleBarInfo(hwnd, &Tbi))
        return FALSE;

    pti->rcTitleBar = Tbi.rcTitleBar;
    for (i = 0; i <= CCHILDREN_TITLEBAR; ++i)
        pti->rgstate[i] = Tbi.rgstate[i];

    Style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    Dpi = GetDpiForWindow(hwnd);
    if (Dpi == 0U)
        Dpi = 96U;

    TbRect.Left = Tbi.rcTitleBar.left;
    TbRect.Top = Tbi.rcTitleBar.top;
    TbRect.Right = Tbi.rcTitleBar.right;
    TbRect.Bottom = Tbi.rcTitleBar.bottom;

    if (U32ComputeTitleBarButtonRects(&TbRect, Dpi,
                                      (Style & WS_MINIMIZEBOX) != 0,
                                      (Style & WS_MAXIMIZEBOX) != 0,
                                      (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_CONTEXTHELP) != 0,
                                      OutRects))
    {
        for (i = 0; i < 6; ++i)
        {
            pti->rgrect[i].left = OutRects[i].Left;
            pti->rgrect[i].top = OutRects[i].Top;
            pti->rgrect[i].right = OutRects[i].Right;
            pti->rgrect[i].bottom = OutRects[i].Bottom;
        }
    }
    else
    {
        ZeroMemory(pti->rgrect, sizeof(pti->rgrect));
    }
    return TRUE;
}
