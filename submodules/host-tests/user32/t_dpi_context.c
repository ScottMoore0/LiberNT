/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     GetDpiFromDpiAwarenessContext and SystemParametersInfoForDpi validation
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdlib.h>
#include <string.h>

#include "subsystems/win/win32k/user/user32/misc/dpi.c"
#include <hostcheck.h>

unsigned int HostChecks, HostCheckFailures;

static DWORD g_last_error = 0;
static UINT g_system_dpi = 144;
static int g_spi_calls = 0;

VOID WINAPI SetLastError(DWORD err) { g_last_error = err; }
DWORD WINAPI GetLastError(void) { return g_last_error; }
UINT WINAPI User32GetSystemDpi(VOID) { return g_system_dpi; }
BOOL WINAPI User32IsDpiVirtualThread(VOID) { return FALSE; }
BOOL WINAPI User32IsDpiVirtualizationActive(VOID) { return FALSE; }
BOOL WINAPI User32IsClassicMode(VOID) { return FALSE; }
INT WINAPI User32GetFoldedPaddedBorder(VOID) { return 0; }
HANDLE WINAPI GetCurrentProcess(VOID) { return (HANDLE)(ULONG_PTR)-1; }
DWORD WINAPI TlsAlloc(VOID) { return 0; }
BOOL WINAPI TlsFree(DWORD idx) { (void)idx; return TRUE; }
LPVOID WINAPI TlsGetValue(DWORD idx) { (void)idx; return NULL; }
BOOL WINAPI TlsSetValue(DWORD idx, LPVOID val) { (void)idx; (void)val; return TRUE; }
INT WINAPI MulDiv(INT n, INT num, INT den) { return den ? (INT)(((LONGLONG)n * num + (den / 2)) / den) : -1; }
INT WINAPI lstrcmpiW(LPCWSTR a, LPCWSTR b) { (void)a; (void)b; return 0; }
BOOL WINAPI InflateRect(LPRECT r, INT dx, INT dy) { r->left -= dx; r->right += dx; r->top -= dy; r->bottom += dy; return TRUE; }
INT WINAPI GetSystemMetrics(INT idx) { (void)idx; return 0; }
HFONT WINAPI CreateFontIndirectW(const LOGFONTW *lf) { (void)lf; return NULL; }
HGDIOBJ WINAPI SelectObject(HDC hdc, HGDIOBJ o) { (void)hdc; (void)o; return NULL; }
BOOL WINAPI DeleteObject(HGDIOBJ o) { (void)o; return TRUE; }
BOOL WINAPI GetTextMetricsW(HDC hdc, LPTEXTMETRICW tm) { (void)hdc; (void)tm; return FALSE; }
INT WINAPI ReleaseDC(HWND hwnd, HDC hdc) { (void)hwnd; (void)hdc; return 1; }
HDC APIENTRY NtUserGetDC(HWND hwnd) { (void)hwnd; return NULL; }
ULONG APIENTRY NtUserGetProcessDpiAwarenessContext(HANDLE h) { (void)h; return NTUSER_DPI_UNAWARE; }
ULONG APIENTRY NtUserGetThreadDpiAwarenessContext(VOID) { return NTUSER_DPI_UNAWARE; }
ULONG APIENTRY NtUserGetWindowDpiAwarenessContext(HWND h) { (void)h; return NTUSER_DPI_UNAWARE; }
ULONG APIENTRY NtUserSetProcessDpiAwarenessContext(ULONG c, ULONG f) { (void)c; (void)f; return 1; }
ULONG APIENTRY NtUserSetThreadDpiAwarenessContext(ULONG c) { (void)c; return NTUSER_DPI_UNAWARE; }
LONG APIENTRY NtUserGetThreadDpiHostingBehavior(VOID) { return 0; }
LONG APIENTRY NtUserSetThreadDpiHostingBehavior(LONG b) { (void)b; return 0; }
LONG APIENTRY NtUserGetWindowDpiHostingBehavior(HWND h) { (void)h; return 0; }
DWORD_PTR APIENTRY NtUserCallHwnd(HWND h, DWORD r) { (void)h; (void)r; return 0; }
DWORD_PTR APIENTRY NtUserCallTwoParam(DWORD_PTR a, DWORD_PTR b, DWORD r) { (void)a; (void)b; (void)r; return 0; }
LONG WINAPI RtlQueryActivationContextApplicationSettings(DWORD f, HANDLE a, const WCHAR *n, const WCHAR *s, WCHAR *b, SIZE_T sz, SIZE_T *w)
{ (void)f;(void)a;(void)n;(void)s;(void)b;(void)sz;(void)w; return -1; }

BOOL WINAPI SystemParametersInfoW(UINT action, UINT param, PVOID data, UINT flags)
{
    (void)param; (void)flags;
    g_spi_calls++;
    if (action == SPI_GETICONTITLELOGFONT && data)
    {
        PLOGFONTW lf = (PLOGFONTW)data;
        memset(lf, 0, sizeof(*lf));
        lf->lfHeight = -18; /* 144 DPI */
        return TRUE;
    }
    return FALSE;
}

static void test_get_dpi_from_context(void)
{
    /* Invalid contexts: NULL and arbitrary bogus handle (0x12345 has non-zero bits in DPI field!) */
    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(NULL) == 0);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);

    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext((DPI_AWARENESS_CONTEXT)(ULONG_PTR)0x12345) == 0);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);

    /* Valid abstract contexts must NOT set ERROR_INVALID_PARAMETER */
    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE) == 96);
    HOST_CHECK(g_last_error == 0);

    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED) == 96);
    HOST_CHECK(g_last_error == 0);

    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE) == 144);
    HOST_CHECK(g_last_error == 0);

    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE) == 0);
    HOST_CHECK(g_last_error == 0);

    g_last_error = 0;
    HOST_CHECK(GetDpiFromDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) == 0);
    HOST_CHECK(g_last_error == 0);
}

static void test_spi_for_dpi(void)
{
    LOGFONTW lf;

    /* Invalid Param for SPI_GETICONTITLELOGFONT must fail with ERROR_INVALID_PARAMETER without calling SPIW */
    memset(&lf, 0xCC, sizeof(lf));
    g_spi_calls = 0;
    g_last_error = 0;
    HOST_CHECK(SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, 4, &lf, 0, 96) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
    HOST_CHECK(g_spi_calls == 0);

    g_last_error = 0;
    HOST_CHECK(SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, 0, &lf, 0, 96) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
    HOST_CHECK(g_spi_calls == 0);

    /* Valid Param == sizeof(LOGFONTW) scales from SystemDpi=144 to 96 (-18 -> -12) */
    g_last_error = 0;
    HOST_CHECK(SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof(LOGFONTW), &lf, 0, 96) == TRUE);
    HOST_CHECK(g_spi_calls == 1);
    HOST_CHECK(lf.lfHeight == -12);

    /* NULL Data rejected cleanly */
    g_last_error = 0;
    HOST_CHECK(SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof(LOGFONTW), NULL, 0, 96) == FALSE);
    HOST_CHECK(g_last_error == ERROR_INVALID_PARAMETER);
}

int main(void)
{
    test_get_dpi_from_context();
    test_spi_for_dpi();
    return HOST_CHECK_DONE();
}
