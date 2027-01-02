/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify ID2D1DeviceContext::GetImageWorldBounds transforms local bounds accurately
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define INITGUID
#define WINE_NO_TRACE_MSGS
#define WINE_NO_DEBUG_MSGS
#define COBJMACROS
#include <math.h>
#include "dll/directx/d2d1/device_context.c"
#include <hostcheck.h>

unsigned char __cdecl __wine_dbg_get_channel_flags(struct __wine_debug_channel *ch) { (void)ch; return 0; }
const char *__cdecl wine_dbg_sprintf(const char *fmt, ...) { (void)fmt; return ""; }
const char *__cdecl wine_dbgstr_wn(const WCHAR *text, int length) { (void)text; (void)length; return ""; }
const char *__cdecl wine_dbgstr_an(const char *text, int length) { (void)text; (void)length; return ""; }
int __cdecl wine_dbg_printf(const char *fmt, ...) { (void)fmt; return 0; }
int __cdecl wine_dbg_log(enum __wine_debug_class cls, struct __wine_debug_channel *ch, const char *func, const char *fmt, ...)
{
    (void)cls; (void)ch; (void)func; (void)fmt; return 0;
}

typedef struct MockBitmap
{
    ID2D1Bitmap iface;
    D2D_SIZE_F dips_size;
    D2D_SIZE_U pixel_size;
    LONG refs;
} MockBitmap;

static HRESULT WINAPI mb_QI(ID2D1Bitmap *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_ID2D1Bitmap) || IsEqualIID(riid, &IID_ID2D1Image) || IsEqualIID(riid, &IID_IUnknown))
    {
        *out = iface;
        ID2D1Bitmap_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mb_AddRef(ID2D1Bitmap *iface)
{
    MockBitmap *b = CONTAINING_RECORD(iface, MockBitmap, iface);
    return (ULONG)++b->refs;
}
static ULONG WINAPI mb_Release(ID2D1Bitmap *iface)
{
    MockBitmap *b = CONTAINING_RECORD(iface, MockBitmap, iface);
    return (ULONG)--b->refs;
}
static D2D1_SIZE_F *WINAPI mb_GetSize(ID2D1Bitmap *iface, D2D1_SIZE_F *ret)
{
    MockBitmap *b = CONTAINING_RECORD(iface, MockBitmap, iface);
    *ret = b->dips_size;
    return ret;
}
static D2D1_SIZE_U *WINAPI mb_GetPixelSize(ID2D1Bitmap *iface, D2D1_SIZE_U *ret)
{
    MockBitmap *b = CONTAINING_RECORD(iface, MockBitmap, iface);
    *ret = b->pixel_size;
    return ret;
}

static ID2D1BitmapVtbl mock_bmp_vtbl;

static int NearRect(const D2D1_RECT_F *r, float l, float t, float ri, float b)
{
    return fabsf(r->left - l) < 0.01f && fabsf(r->top - t) < 0.01f &&
           fabsf(r->right - ri) < 0.01f && fabsf(r->bottom - b) < 0.01f;
}

int main(void)
{
    struct d2d_device_context ctx;
    MockBitmap bmp96  = { { &mock_bmp_vtbl }, { 100.0f, 50.0f }, { 100, 50 }, 1 };
    MockBitmap bmp192 = { { &mock_bmp_vtbl }, {  50.0f, 25.0f }, { 100, 50 }, 1 };
    D2D1_RECT_F rc;

    mock_bmp_vtbl.QueryInterface = mb_QI;
    mock_bmp_vtbl.AddRef = mb_AddRef;
    mock_bmp_vtbl.Release = mb_Release;
    mock_bmp_vtbl.GetSize = mb_GetSize;
    mock_bmp_vtbl.GetPixelSize = mb_GetPixelSize;

    memset(&ctx, 0, sizeof(ctx));
    ctx.ID2D1DeviceContext6_iface.lpVtbl = &d2d_device_context_vtbl;
    ctx.drawing_state.unitMode = D2D1_UNIT_MODE_DIPS;
    ctx.drawing_state.transform = identity;

    /* NULL argument guards */
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, NULL, &rc) == E_INVALIDARG);
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, NULL) == E_INVALIDARG);

    /* Identity transform */
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 0.0f, 0.0f, 100.0f, 50.0f));

    /* Scale (2,3) + Translate (10,20) */
    ctx.drawing_state.transform._11 = 2.0f; ctx.drawing_state.transform._12 = 0.0f;
    ctx.drawing_state.transform._21 = 0.0f; ctx.drawing_state.transform._22 = 3.0f;
    ctx.drawing_state.transform._31 = 10.0f; ctx.drawing_state.transform._32 = 20.0f;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 10.0f, 20.0f, 210.0f, 170.0f));

    /* 90-degree rotation + Translate (50,0) */
    ctx.drawing_state.transform._11 = 0.0f;  ctx.drawing_state.transform._12 = 1.0f;
    ctx.drawing_state.transform._21 = -1.0f; ctx.drawing_state.transform._22 = 0.0f;
    ctx.drawing_state.transform._31 = 50.0f; ctx.drawing_state.transform._32 = 0.0f;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 0.0f, 0.0f, 50.0f, 100.0f));

    /* Skew transform exercises all 4 corners */
    ctx.drawing_state.transform._11 = 1.0f; ctx.drawing_state.transform._12 = 0.5f;
    ctx.drawing_state.transform._21 = 0.5f; ctx.drawing_state.transform._22 = 1.0f;
    ctx.drawing_state.transform._31 = 0.0f; ctx.drawing_state.transform._32 = 0.0f;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 0.0f, 0.0f, 125.0f, 100.0f));

    /* Negative flip (-1,-1) + Translate (10,20) */
    ctx.drawing_state.transform._11 = -1.0f; ctx.drawing_state.transform._12 = 0.0f;
    ctx.drawing_state.transform._21 = 0.0f;  ctx.drawing_state.transform._22 = -1.0f;
    ctx.drawing_state.transform._31 = 10.0f; ctx.drawing_state.transform._32 = 20.0f;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp96.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, -90.0f, -30.0f, 10.0f, 20.0f));

    /* 192-DPI bitmap in DIPS vs PIXELS unit mode */
    ctx.drawing_state.transform = identity;
    ctx.drawing_state.unitMode = D2D1_UNIT_MODE_DIPS;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp192.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 0.0f, 0.0f, 50.0f, 25.0f));

    ctx.drawing_state.unitMode = D2D1_UNIT_MODE_PIXELS;
    HOST_CHECK(d2d_device_context_GetImageWorldBounds(&ctx.ID2D1DeviceContext6_iface, (ID2D1Image *)&bmp192.iface, &rc) == S_OK);
    HOST_CHECK(NearRect(&rc, 0.0f, 0.0f, 100.0f, 50.0f));

    HOST_CHECK(bmp96.refs == 1 && bmp192.refs == 1);
    return HOST_CHECK_DONE();
}
