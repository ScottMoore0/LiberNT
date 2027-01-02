/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test IDWriteFontFallbackBuilder insertion-order priority and mapping fallthrough
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <initguid.h>
#include <dwrite_2.h>

typedef struct _FB_SOURCE
{
    IDWriteTextAnalysisSource iface;
    const WCHAR *Text;
    UINT32 Length;
} FB_SOURCE;

static HRESULT WINAPI Fb_QueryInterface(IDWriteTextAnalysisSource *iface, REFIID riid, void **ppv)
{
    if (IsEqualIID(riid, &IID_IDWriteTextAnalysisSource) || IsEqualIID(riid, &IID_IUnknown))
    {
        *ppv = iface;
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI Fb_AddRef(IDWriteTextAnalysisSource *iface) { return 2; }
static ULONG WINAPI Fb_Release(IDWriteTextAnalysisSource *iface) { return 1; }
static HRESULT WINAPI Fb_GetTextAt(IDWriteTextAnalysisSource *iface, UINT32 pos, const WCHAR **text, UINT32 *len)
{
    FB_SOURCE *s = CONTAINING_RECORD(iface, FB_SOURCE, iface);
    if (pos >= s->Length) { *text = NULL; *len = 0; }
    else { *text = s->Text + pos; *len = s->Length - pos; }
    return S_OK;
}
static HRESULT WINAPI Fb_GetTextBefore(IDWriteTextAnalysisSource *iface, UINT32 pos, const WCHAR **text, UINT32 *len)
{
    *text = NULL; *len = 0; return S_OK;
}
static DWRITE_READING_DIRECTION WINAPI Fb_GetDir(IDWriteTextAnalysisSource *iface)
{
    return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
}
static HRESULT WINAPI Fb_GetLocale(IDWriteTextAnalysisSource *iface, UINT32 pos, UINT32 *len, const WCHAR **locale)
{
    FB_SOURCE *s = CONTAINING_RECORD(iface, FB_SOURCE, iface);
    *locale = L"en-US";
    *len = pos < s->Length ? s->Length - pos : 0;
    return S_OK;
}
static HRESULT WINAPI Fb_GetNumSub(IDWriteTextAnalysisSource *iface, UINT32 pos, UINT32 *len,
                                   IDWriteNumberSubstitution **sub)
{
    *sub = NULL; *len = 0; return S_OK;
}

static IDWriteTextAnalysisSourceVtbl FbSourceVtbl = {
    Fb_QueryInterface, Fb_AddRef, Fb_Release, Fb_GetTextAt, Fb_GetTextBefore, Fb_GetDir, Fb_GetLocale, Fb_GetNumSub
};

START_TEST(FallbackPriority)
{
    IDWriteFactory2 *Factory = NULL;
    IDWriteFontCollection *Sys = NULL;
    IDWriteFontFallbackBuilder *Builder = NULL;
    IDWriteFontFallback *Fallback = NULL;
    DWRITE_UNICODE_RANGE RangeAll = { 'A', 'Z' };
    DWRITE_UNICODE_RANGE RangeSub = { 'A', 'E' };
    const WCHAR *FamFirst[] = { L"Consolas", L"Segoe UI", L"Arial" };
    const WCHAR *FamSecond[] = { L"Tahoma", L"Arial" };
    const WCHAR *FamMissing[] = { L"LiberNT_NonExistent_Fallback_Font" };
    WCHAR Ch = L'A';
    FB_SOURCE Src = { { &FbSourceVtbl }, &Ch, 1 };
    IDWriteFont *Font = NULL;
    UINT32 Mapped = 0;
    FLOAT Scale = 0.0f;
    HRESULT hr;

    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory2, (IUnknown **)&Factory);
    ok_hex(hr, S_OK);
    if (FAILED(hr))
        return;

    hr = IDWriteFactory2_GetSystemFontCollection(Factory, &Sys, FALSE);
    ok_hex(hr, S_OK);
    if (FAILED(hr))
    {
        IDWriteFactory2_Release(Factory);
        return;
    }

    /* 1. Earlier NULL-collection mapping takes priority over later explicit-collection mapping */
    hr = IDWriteFactory2_CreateFontFallbackBuilder(Factory, &Builder);
    ok_hex(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        ok_hex(IDWriteFontFallbackBuilder_AddMapping(Builder, &RangeAll, 1, FamFirst, ARRAYSIZE(FamFirst),
                                                     NULL, NULL, NULL, 1.5f), S_OK);
        ok_hex(IDWriteFontFallbackBuilder_AddMapping(Builder, &RangeSub, 1, FamSecond, ARRAYSIZE(FamSecond),
                                                     Sys, NULL, NULL, 2.5f), S_OK);
        hr = IDWriteFontFallbackBuilder_CreateFontFallback(Builder, &Fallback);
        ok_hex(hr, S_OK);
        if (SUCCEEDED(hr))
        {
            hr = IDWriteFontFallback_MapCharacters(Fallback, &Src.iface, 0, 1, NULL, NULL,
                                                   DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                                   DWRITE_FONT_STRETCH_NORMAL, &Mapped, &Font, &Scale);
            ok_hex(hr, S_OK);
            ok_dec(Mapped, 1);
            ok(Font != NULL, "Expected first mapping font\n");
            ok(Scale == 1.5f, "Expected scale 1.5 (first mapping), got %f\n", Scale);
            if (Font) IDWriteFont_Release(Font);
            IDWriteFontFallback_Release(Fallback);
        }
        IDWriteFontFallbackBuilder_Release(Builder);
    }

    /* 2. Missing font in earlier mapping falls through to later mapping */
    hr = IDWriteFactory2_CreateFontFallbackBuilder(Factory, &Builder);
    ok_hex(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        ok_hex(IDWriteFontFallbackBuilder_AddMapping(Builder, &RangeAll, 1, FamMissing, 1,
                                                     NULL, NULL, NULL, 2.0f), S_OK);
        ok_hex(IDWriteFontFallbackBuilder_AddMapping(Builder, &RangeAll, 1, FamSecond, ARRAYSIZE(FamSecond),
                                                     NULL, NULL, NULL, 3.0f), S_OK);
        hr = IDWriteFontFallbackBuilder_CreateFontFallback(Builder, &Fallback);
        ok_hex(hr, S_OK);
        if (SUCCEEDED(hr))
        {
            Font = NULL;
            Mapped = 0;
            Scale = 0.0f;
            hr = IDWriteFontFallback_MapCharacters(Fallback, &Src.iface, 0, 1, NULL, NULL,
                                                   DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                                   DWRITE_FONT_STRETCH_NORMAL, &Mapped, &Font, &Scale);
            ok_hex(hr, S_OK);
            ok_dec(Mapped, 1);
            ok(Font != NULL, "Expected fallthrough font\n");
            ok(Scale == 3.0f, "Expected scale 3.0 (fallthrough mapping), got %f\n", Scale);
            if (Font) IDWriteFont_Release(Font);
            IDWriteFontFallback_Release(Fallback);
        }
        IDWriteFontFallbackBuilder_Release(Builder);
    }

    IDWriteFontCollection_Release(Sys);
    IDWriteFactory2_Release(Factory);
}
