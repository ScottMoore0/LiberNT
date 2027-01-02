/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test ID2D1DeviceContext::GetImageWorldBounds across transforms and unit modes
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <math.h>
#include <d3d11.h>
#include <d2d1_1.h>

static void
CheckRect(const D2D1_RECT_F *Got, float L, float T, float R, float B, const char *Label)
{
    ok(fabsf(Got->left - L) < 0.01f && fabsf(Got->top - T) < 0.01f &&
       fabsf(Got->right - R) < 0.01f && fabsf(Got->bottom - B) < 0.01f,
       "%s: got [%.2f, %.2f, %.2f, %.2f], expected [%.2f, %.2f, %.2f, %.2f]\n",
       Label, Got->left, Got->top, Got->right, Got->bottom, L, T, R, B);
}

START_TEST(ImageWorldBounds)
{
    static const D2D1_BITMAP_PROPERTIES1 Props96 = {
        {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
        96.0f, 96.0f, D2D1_BITMAP_OPTIONS_NONE, NULL
    };
    static const D2D1_BITMAP_PROPERTIES1 Props192 = {
        {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
        192.0f, 192.0f, D2D1_BITMAP_OPTIONS_NONE, NULL
    };
    static const D2D1_MATRIX_3X2_F Identity = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}}};
    static const D2D1_MATRIX_3X2_F ScaleTrans = {{{2.0f, 0.0f, 0.0f, 3.0f, 10.0f, 20.0f}}};
    static const D2D1_MATRIX_3X2_F Rot90 = {{{0.0f, 1.0f, -1.0f, 0.0f, 50.0f, 0.0f}}};
    static const D2D1_MATRIX_3X2_F Flip = {{{-1.0f, 0.0f, 0.0f, -1.0f, 10.0f, 20.0f}}};
    D2D1_SIZE_U Size = {100, 50};
    ID3D11Device *D3dDevice = NULL;
    IDXGIDevice *Dxgi = NULL;
    ID2D1Factory1 *Factory = NULL;
    ID2D1Device *Device = NULL;
    ID2D1DeviceContext *Ctx = NULL;
    ID2D1Bitmap1 *Bmp96 = NULL;
    ID2D1Bitmap1 *Bmp192 = NULL;
    D2D1_RECT_F Rect;
    D3D_FEATURE_LEVEL Level;
    HRESULT hr;

    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                           NULL, 0, D3D11_SDK_VERSION, &D3dDevice, &Level, NULL);
    if (FAILED(hr))
    {
        skip("D3D11 WARP device unavailable: 0x%lx\n", hr);
        return;
    }

    hr = ID3D11Device_QueryInterface(D3dDevice, &IID_IDXGIDevice, (void **)&Dxgi);
    ok_hr(hr, S_OK);
    if (SUCCEEDED(hr))
        hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory1, NULL, (void **)&Factory);
    if (SUCCEEDED(hr))
        hr = ID2D1Factory1_CreateDevice(Factory, Dxgi, &Device);
    if (SUCCEEDED(hr))
        hr = ID2D1Device_CreateDeviceContext(Device, D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &Ctx);
    if (SUCCEEDED(hr))
        hr = ID2D1DeviceContext_CreateBitmap(Ctx, Size, NULL, 0, &Props96, &Bmp96);
    if (SUCCEEDED(hr))
        hr = ID2D1DeviceContext_CreateBitmap(Ctx, Size, NULL, 0, &Props192, &Bmp192);
    ok_hr(hr, S_OK);

    if (SUCCEEDED(hr))
    {
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp96, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, 0.0f, 0.0f, 100.0f, 50.0f, "Identity");

        ID2D1DeviceContext_SetTransform(Ctx, &ScaleTrans);
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp96, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, 10.0f, 20.0f, 210.0f, 170.0f, "Scale+Trans");

        ID2D1DeviceContext_SetTransform(Ctx, &Rot90);
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp96, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, 0.0f, 0.0f, 50.0f, 100.0f, "Rot90+Trans");

        ID2D1DeviceContext_SetTransform(Ctx, &Flip);
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp96, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, -90.0f, -30.0f, 10.0f, 20.0f, "Flip+Trans");

        ID2D1DeviceContext_SetTransform(Ctx, &Identity);
        ID2D1DeviceContext_SetUnitMode(Ctx, D2D1_UNIT_MODE_DIPS);
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp192, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, 0.0f, 0.0f, 50.0f, 25.0f, "Bmp192 DIPS");

        ID2D1DeviceContext_SetUnitMode(Ctx, D2D1_UNIT_MODE_PIXELS);
        hr = ID2D1DeviceContext_GetImageWorldBounds(Ctx, (ID2D1Image *)Bmp192, &Rect);
        ok_hr(hr, S_OK);
        CheckRect(&Rect, 0.0f, 0.0f, 100.0f, 50.0f, "Bmp192 PIXELS");
    }

    if (Bmp192) ID2D1Bitmap1_Release(Bmp192);
    if (Bmp96) ID2D1Bitmap1_Release(Bmp96);
    if (Ctx) ID2D1DeviceContext_Release(Ctx);
    if (Device) ID2D1Device_Release(Device);
    if (Factory) ID2D1Factory1_Release(Factory);
    if (Dxgi) IDXGIDevice_Release(Dxgi);
    if (D3dDevice) ID3D11Device_Release(D3dDevice);
}
