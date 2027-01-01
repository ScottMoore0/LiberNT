/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Time picker changes update the timedate analog clock control
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef int BOOL;
typedef int INT;
typedef unsigned int UINT;
typedef unsigned short WORD;
typedef unsigned long DWORD;
typedef long LONG;
typedef intptr_t INT_PTR, LONG_PTR, LRESULT;
typedef uintptr_t UINT_PTR, WPARAM;
typedef intptr_t LPARAM;
typedef void VOID, *PVOID, *LPVOID, *HANDLE, *HWND, *HDC, *HBRUSH, *HPEN, *HBITMAP, *HGDIOBJ, *HINSTANCE, *HCURSOR;
typedef uint16_t WCHAR;
typedef WCHAR *PWSTR, *LPWSTR;
typedef const WCHAR *PCWSTR, *LPCWSTR;
typedef WORD ATOM;
typedef LONG_PTR (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef INT_PTR (*DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef LONG (*APPLET_PROC)(HWND, UINT, LPARAM, LPARAM);

#define TRUE 1
#define FALSE 0
#define CALLBACK
#define WINAPI
#define IN
#define OUT
#define UNREFERENCED_PARAMETER(x) ((void)(x))
#define LOWORD(l) ((WORD)((l) & 0xffff))
#define HIWORD(l) ((WORD)(((l) >> 16) & 0xffff))
#define RGB(r,g,b) ((DWORD)((r) | ((g) << 8) | ((b) << 16)))
#define min(a,b) ((a) < (b) ? (a) : (b))

#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_SIZE 0x0005
#define WM_PAINT 0x000F
#define WM_ERASEBKGND 0x0014
#define WM_TIMECHANGE 0x001E
#define WM_TIMER 0x0113
#define WM_USER 0x0400
#define WM_PRINT 0x0317
#define GWLP_USERDATA (-21)
#define HEAP_ZERO_MEMORY 0x00000008
#define PS_SOLID 0
#define OBJ_PEN 1
#define BLACK_PEN 7
#define WHITE_BRUSH 0
#define MM_ISOTROPIC 7
#define SRCCOPY 0x00CC0020
#define PRF_CLIENT 0x00000004
#define PRF_ERASEBKGND 0x00000008
#define IDC_ARROW ((LPCWSTR)32512)
#define COLOR_BTNFACE 15

typedef struct _SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;
typedef struct _POINT { LONG x, y; } POINT;
typedef struct _RECT { LONG left, top, right, bottom; } RECT;
typedef struct _PAINTSTRUCT { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore; BOOL fIncUpdate; unsigned char rgbReserved[32]; } PAINTSTRUCT;
typedef struct _NMHDR { HWND hwndFrom; UINT_PTR idFrom; UINT code; } NMHDR, *LPNMHDR;
typedef struct _WNDCLASSEXW {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra;
    HINSTANCE hInstance; HANDLE hIcon; HCURSOR hCursor; HBRUSH hbrBackground;
    LPCWSTR lpszMenuName, lpszClassName; HANDLE hIconSm;
} WNDCLASSEXW;

#define _TIMEDATE_H
#define ID_TIMER 1
#define CLM_STOPCLOCK (WM_USER + 1)
#define CLM_STARTCLOCK (WM_USER + 2)
#define CLM_SETTIME (WM_USER + 3)
static HINSTANCE hApplet;
static LONG_PTR StoredUserData;
static int InvalidateCalls;
static int TimerKilled;
static SYSTEMTIME StubNow = { 2027, 1, 5, 1, 10, 15, 30, 0 };

static HANDLE GetProcessHeap(void) { return (HANDLE)1; }
static void *HeapAlloc(HANDLE h, DWORD flags, size_t n) { (void)h; return (flags & HEAP_ZERO_MEMORY) ? calloc(1, n) : malloc(n); }
static BOOL HeapFree(HANDLE h, DWORD flags, void *p) { (void)h; (void)flags; free(p); return TRUE; }
static void CopyMemory(void *d, const void *s, size_t n) { memcpy(d, s, n); }
static LONG_PTR GetWindowLongPtrW(HWND w, int i) { (void)w; (void)i; return StoredUserData; }
static LONG_PTR SetWindowLongPtrW(HWND w, int i, LONG_PTR v) { (void)w; (void)i; LONG_PTR old = StoredUserData; StoredUserData = v; return old; }
static HPEN CreatePen(int s, int w, DWORD c) { (void)s; (void)w; (void)c; return (HPEN)1; }
static HBRUSH CreateSolidBrush(DWORD c) { (void)c; return (HBRUSH)2; }
static BOOL DeleteObject(HGDIOBJ o) { (void)o; return TRUE; }
static HGDIOBJ SelectObject(HDC dc, HGDIOBJ o) { (void)dc; return o; }
static HGDIOBJ GetCurrentObject(HDC dc, UINT t) { (void)dc; (void)t; return (HGDIOBJ)1; }
static HGDIOBJ GetStockObject(int i) { (void)i; return (HGDIOBJ)1; }
static BOOL Ellipse(HDC dc, int a, int b, int c, int d) { (void)dc;(void)a;(void)b;(void)c;(void)d; return TRUE; }
static BOOL Polygon(HDC dc, const POINT *pt, int n) { (void)dc;(void)pt;(void)n; return TRUE; }
static void GetLocalTime(LPSYSTEMTIME st) { *st = StubNow; }
static UINT_PTR SetTimer(HWND w, UINT_PTR id, UINT ms, void *cb) { (void)w;(void)id;(void)ms;(void)cb; return 1; }
static BOOL KillTimer(HWND w, UINT_PTR id) { (void)w;(void)id; TimerKilled++; return TRUE; }
static BOOL InvalidateRect(HWND w, const RECT *r, BOOL e) { (void)w;(void)r;(void)e; InvalidateCalls++; return TRUE; }
static HDC BeginPaint(HWND w, PAINTSTRUCT *ps) { (void)w; memset(ps, 0, sizeof(*ps)); return (HDC)1; }
static BOOL EndPaint(HWND w, const PAINTSTRUCT *ps) { (void)w;(void)ps; return TRUE; }
static HDC CreateCompatibleDC(HDC dc) { (void)dc; return NULL; }
static BOOL DeleteDC(HDC dc) { (void)dc; return TRUE; }
static HBITMAP CreateCompatibleBitmap(HDC dc, int w, int h) { (void)dc;(void)w;(void)h; return NULL; }
static HWND GetParent(HWND w) { (void)w; return NULL; }
static BOOL SetRect(RECT *r, int a, int b, int c, int d) { r->left=a;r->top=b;r->right=c;r->bottom=d; return TRUE; }
static int MapWindowPoints(HWND a, HWND b, POINT *p, UINT c) { (void)a;(void)b;(void)p;(void)c; return 0; }
static BOOL OffsetViewportOrgEx(HDC dc, int x, int y, POINT *p) { (void)dc;(void)x;(void)y;(void)p; return TRUE; }
static LRESULT SendMessage(HWND w, UINT m, WPARAM wp, LPARAM lp) { (void)w;(void)m;(void)wp;(void)lp; return 0; }
static BOOL SetViewportOrgEx(HDC dc, int x, int y, POINT *p) { (void)dc;(void)x;(void)y;(void)p; return TRUE; }
static int SetMapMode(HDC dc, int m) { (void)dc;(void)m; return 1; }
static BOOL SetWindowExtEx(HDC dc, int x, int y, void *s) { (void)dc;(void)x;(void)y;(void)s; return TRUE; }
static BOOL SetViewportExtEx(HDC dc, int x, int y, void *s) { (void)dc;(void)x;(void)y;(void)s; return TRUE; }
static BOOL BitBlt(HDC a, int b, int c, int d, int e, HDC f, int g, int h, DWORD i) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; return TRUE; }
static LRESULT DefWindowProcW(HWND w, UINT m, WPARAM wp, LPARAM lp) { (void)w;(void)m;(void)wp;(void)lp; return 0; }
static HCURSOR LoadCursorW(HINSTANCE h, LPCWSTR n) { (void)h;(void)n; return (HCURSOR)1; }
static ATOM RegisterClassExW(const WNDCLASSEXW *wc) { (void)wc; return 1; }
static BOOL UnregisterClassW(LPCWSTR n, HINSTANCE h) { (void)n;(void)h; return TRUE; }

#include "dll/cpl/timedate/clock.c"

static int Checks, Failures;
#define CHECK(cond) do { Checks++; if (!(cond)) { Failures++; fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void)
{
    HWND hwnd = (HWND)0x100;
    SYSTEMTIME Input = { 2027, 1, 5, 1, 21, 42, 55, 0 };
    PCLOCKDATA Data;

    ClockWndProc(hwnd, WM_CREATE, 0, 0);
    Data = (PCLOCKDATA)StoredUserData;
    CHECK(Data != NULL);
    CHECK(Data->stPrevious.wHour == 10 && Data->stPrevious.wMinute == 15 && Data->stPrevious.wSecond == 30);

    ClockWndProc(hwnd, CLM_STOPCLOCK, 0, 0);
    CHECK(TimerKilled == 1 && !Data->bTimer);

    InvalidateCalls = 0;
    ClockWndProc(hwnd, CLM_SETTIME, 0, (LPARAM)&Input);
    CHECK(Data->stCurrent.wHour == 21 && Data->stCurrent.wMinute == 42 && Data->stCurrent.wSecond == 55);
    CHECK(Data->stPrevious.wHour == 21 && Data->stPrevious.wMinute == 42 && Data->stPrevious.wSecond == 55);
    CHECK(InvalidateCalls == 1);

    /* NULL lParam must be ignored safely */
    InvalidateCalls = 0;
    ClockWndProc(hwnd, CLM_SETTIME, 0, 0);
    CHECK(Data->stPrevious.wHour == 21 && InvalidateCalls == 0);

    ClockWndProc(hwnd, WM_DESTROY, 0, 0);
    printf("%d checks, %d failures\n", Checks, Failures);
    return Failures ? 1 : 0;
}
