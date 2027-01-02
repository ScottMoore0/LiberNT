/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify IDWriteFontFallbackBuilder preserves insertion order and MapCharacters falls through
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define INITGUID
#define WINE_NO_TRACE_MSGS
#define WINE_NO_DEBUG_MSGS
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static unsigned short host_towlower16(unsigned short c)
{
    return (c >= 'A' && c <= 'Z') ? (unsigned short)(c + ('a' - 'A')) : c;
}

static int host_wcsicmp16(const unsigned short *a, const unsigned short *b)
{
    while (*a && host_towlower16(*a) == host_towlower16(*b)) { ++a; ++b; }
    return (int)host_towlower16(*a) - (int)host_towlower16(*b);
}

static int host_wcsnicmp16(const unsigned short *a, const unsigned short *b, size_t n)
{
    while (n && *a && host_towlower16(*a) == host_towlower16(*b)) { ++a; ++b; --n; }
    return n ? ((int)host_towlower16(*a) - (int)host_towlower16(*b)) : 0;
}

static unsigned short *host_wcsdup16(const unsigned short *s)
{
    size_t len = 0;
    unsigned short *out;
    if (!s) return NULL;
    while (s[len]) ++len;
    out = malloc((len + 1) * sizeof(unsigned short));
    if (out) memcpy(out, s, (len + 1) * sizeof(unsigned short));
    return out;
}

static unsigned short *host_wcstok_s16(unsigned short *str, const unsigned short *delim, unsigned short **ctx)
{
    unsigned short *p = str ? str : *ctx;
    unsigned short *start;
    if (!p) return NULL;
    while (*p)
    {
        const unsigned short *d = delim;
        while (*d && *d != *p) ++d;
        if (!*d) break;
        ++p;
    }
    if (!*p) { *ctx = NULL; return NULL; }
    start = p;
    while (*p)
    {
        const unsigned short *d = delim;
        while (*d && *d != *p) ++d;
        if (*d) { *p++ = 0; *ctx = p; return start; }
        ++p;
    }
    *ctx = NULL;
    return start;
}

#define wcsicmp(a, b)      host_wcsicmp16((const unsigned short *)(a), (const unsigned short *)(b))
#define wcsnicmp(a, b, n)  host_wcsnicmp16((const unsigned short *)(a), (const unsigned short *)(b), (n))
#define wcsdup(s)          ((WCHAR *)host_wcsdup16((const unsigned short *)(s)))
#define wcstok_s(s, d, c)  ((WCHAR *)host_wcstok_s16((unsigned short *)(s), (const unsigned short *)(d), (unsigned short **)(c)))

#include "dll/win32/dwrite/analyzer.c"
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

const unsigned short wine_linebreak_table[1] = { 0 };
const unsigned short wine_scripts_table[1] = { 0 };
const unsigned short bidi_direction_table[1] = { 0 };

/* Mock font / family / collection / factory / text source */
typedef struct MockFont
{
    IDWriteFont3 iface;
    const WCHAR *name;
    UINT32 min_ch;
    UINT32 max_ch;
    LONG refs;
} MockFont;

static HRESULT WINAPI mf_QI(IDWriteFont3 *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IDWriteFont3) || IsEqualIID(riid, &IID_IDWriteFont) || IsEqualIID(riid, &IID_IUnknown))
    {
        *out = iface;
        IDWriteFont3_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mf_AddRef(IDWriteFont3 *iface)
{
    MockFont *f = CONTAINING_RECORD(iface, MockFont, iface);
    return (ULONG)++f->refs;
}
static ULONG WINAPI mf_Release(IDWriteFont3 *iface)
{
    MockFont *f = CONTAINING_RECORD(iface, MockFont, iface);
    return (ULONG)--f->refs;
}
static BOOL WINAPI mf_HasCharacter3(IDWriteFont3 *iface, UINT32 ch)
{
    MockFont *f = CONTAINING_RECORD(iface, MockFont, iface);
    return ch >= f->min_ch && ch <= f->max_ch;
}

static IDWriteFont3Vtbl mock_font_vtbl;

typedef struct MockFamily
{
    IDWriteFontFamily iface;
    MockFont *font;
} MockFamily;

static HRESULT WINAPI mfam_QI(IDWriteFontFamily *iface, REFIID riid, void **out)
{
    (void)riid;
    *out = iface;
    return S_OK;
}
static ULONG WINAPI mfam_AddRef(IDWriteFontFamily *iface) { (void)iface; return 2; }
static ULONG WINAPI mfam_Release(IDWriteFontFamily *iface) { (void)iface; return 1; }
static HRESULT WINAPI mfam_GetFirstMatchingFont(IDWriteFontFamily *iface, DWRITE_FONT_WEIGHT w,
        DWRITE_FONT_STRETCH st, DWRITE_FONT_STYLE sy, IDWriteFont **font)
{
    MockFamily *fam = CONTAINING_RECORD(iface, MockFamily, iface);
    (void)w; (void)st; (void)sy;
    *font = (IDWriteFont *)&fam->font->iface;
    IDWriteFont3_AddRef(&fam->font->iface);
    return S_OK;
}

static IDWriteFontFamilyVtbl mock_family_vtbl;

typedef struct MockCollection
{
    IDWriteFontCollection iface;
    MockFamily *families;
    UINT32 count;
    LONG refs;
} MockCollection;

static HRESULT WINAPI mc_QI(IDWriteFontCollection *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IDWriteFontCollection) || IsEqualIID(riid, &IID_IUnknown))
    {
        *out = iface;
        IDWriteFontCollection_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mc_AddRef(IDWriteFontCollection *iface)
{
    MockCollection *c = CONTAINING_RECORD(iface, MockCollection, iface);
    return (ULONG)++c->refs;
}
static ULONG WINAPI mc_Release(IDWriteFontCollection *iface)
{
    MockCollection *c = CONTAINING_RECORD(iface, MockCollection, iface);
    return (ULONG)--c->refs;
}
static HRESULT WINAPI mc_FindFamilyName(IDWriteFontCollection *iface, const WCHAR *name, UINT32 *idx, BOOL *exists)
{
    MockCollection *c = CONTAINING_RECORD(iface, MockCollection, iface);
    UINT32 i;
    for (i = 0; i < c->count; ++i)
    {
        if (!wcsicmp(c->families[i].font->name, name))
        {
            *idx = i;
            *exists = TRUE;
            return S_OK;
        }
    }
    *idx = ~0u;
    *exists = FALSE;
    return S_OK;
}
static HRESULT WINAPI mc_GetFontFamily(IDWriteFontCollection *iface, UINT32 idx, IDWriteFontFamily **fam)
{
    MockCollection *c = CONTAINING_RECORD(iface, MockCollection, iface);
    if (idx >= c->count) return E_INVALIDARG;
    *fam = &c->families[idx].iface;
    return S_OK;
}

static IDWriteFontCollectionVtbl mock_collection_vtbl;

typedef struct MockFactory
{
    IDWriteFactory7 iface;
    MockCollection *sys_coll;
    LONG refs;
} MockFactory;

static ULONG WINAPI mfac_AddRef(IDWriteFactory7 *iface)
{
    MockFactory *f = CONTAINING_RECORD(iface, MockFactory, iface);
    return (ULONG)++f->refs;
}
static ULONG WINAPI mfac_Release(IDWriteFactory7 *iface)
{
    MockFactory *f = CONTAINING_RECORD(iface, MockFactory, iface);
    return (ULONG)--f->refs;
}
static HRESULT WINAPI mfac_GetSystemFontCollection(IDWriteFactory7 *iface, IDWriteFontCollection **coll, BOOL check)
{
    MockFactory *f = CONTAINING_RECORD(iface, MockFactory, iface);
    (void)check;
    *coll = &f->sys_coll->iface;
    IDWriteFontCollection_AddRef(*coll);
    return S_OK;
}

static IDWriteFactory7Vtbl mock_factory_vtbl;

void factory_internal_addref(IDWriteFactory7 *iface)
{
    mfac_AddRef(iface);
}

void factory_internal_release(IDWriteFactory7 *iface)
{
    mfac_Release(iface);
}

typedef struct MockSource
{
    IDWriteTextAnalysisSource iface;
    const WCHAR *text;
    UINT32 len;
    const WCHAR *locale;
} MockSource;

static HRESULT WINAPI ms_QI(IDWriteTextAnalysisSource *i, REFIID r, void **p)
{
    if (IsEqualIID(r, &IID_IDWriteTextAnalysisSource) || IsEqualIID(r, &IID_IUnknown))
    {
        *p = i;
        return S_OK;
    }
    *p = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ms_AddRef(IDWriteTextAnalysisSource *i) { (void)i; return 2; }
static ULONG WINAPI ms_Release(IDWriteTextAnalysisSource *i) { (void)i; return 1; }
static HRESULT WINAPI ms_GetTextAt(IDWriteTextAnalysisSource *i, UINT32 pos, const WCHAR **t, UINT32 *l)
{
    MockSource *s = CONTAINING_RECORD(i, MockSource, iface);
    if (pos >= s->len) { *t = NULL; *l = 0; } else { *t = s->text + pos; *l = s->len - pos; }
    return S_OK;
}
static HRESULT WINAPI ms_GetTextBefore(IDWriteTextAnalysisSource *i, UINT32 pos, const WCHAR **t, UINT32 *l)
{
    (void)i; (void)pos; *t = NULL; *l = 0; return S_OK;
}
static DWRITE_READING_DIRECTION WINAPI ms_GetDir(IDWriteTextAnalysisSource *i)
{
    (void)i; return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
}
static HRESULT WINAPI ms_GetLocale(IDWriteTextAnalysisSource *i, UINT32 pos, UINT32 *l, const WCHAR **loc)
{
    MockSource *s = CONTAINING_RECORD(i, MockSource, iface);
    *loc = s->locale;
    *l = pos < s->len ? s->len - pos : 0;
    return S_OK;
}
static HRESULT WINAPI ms_GetNumSub(IDWriteTextAnalysisSource *i, UINT32 pos, UINT32 *l, IDWriteNumberSubstitution **sub)
{
    (void)i; (void)pos; *sub = NULL; *l = 0; return S_OK;
}

static IDWriteTextAnalysisSourceVtbl mock_source_vtbl = {
    ms_QI, ms_AddRef, ms_Release, ms_GetTextAt, ms_GetTextBefore, ms_GetDir, ms_GetLocale, ms_GetNumSub
};

static const WCHAR *MapOne(IDWriteFontFallback *fb, const WCHAR *text, UINT32 len, UINT32 *mapped, FLOAT *scale)
{
    MockSource src = { { &mock_source_vtbl }, text, len, L"en-US" };
    IDWriteFont *font = NULL;
    HRESULT hr;
    const WCHAR *name = NULL;

    hr = IDWriteFontFallback_MapCharacters(fb, &src.iface, 0, len, NULL, NULL,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            mapped, &font, scale);
    HOST_CHECK(hr == S_OK);
    if (font)
    {
        MockFont *mf = CONTAINING_RECORD((IDWriteFont3 *)font, MockFont, iface);
        name = mf->name;
        IDWriteFont_Release(font);
    }
    return name;
}

int main(void)
{
    MockFont fConsolas = { { &mock_font_vtbl }, L"Consolas", 'A', 'Z', 1 };
    MockFont fArial    = { { &mock_font_vtbl }, L"Arial",    'A', 'Z', 1 };
    MockFont fLimited  = { { &mock_font_vtbl }, L"Limited",  'A', 'A', 1 };
    MockFont fCustom   = { { &mock_font_vtbl }, L"CustomOnly", 'A', 'Z', 1 };
    MockFont fEmoji    = { { &mock_font_vtbl }, L"EmojiFont", 0x1F300, 0x1F9FF, 1 };
    MockFont fCjk      = { { &mock_font_vtbl }, L"CjkFont",  0x4E00, 0x9FFF, 1 };

    MockFamily sysFams[5] = {
        { { &mock_family_vtbl }, &fConsolas },
        { { &mock_family_vtbl }, &fArial },
        { { &mock_family_vtbl }, &fLimited },
        { { &mock_family_vtbl }, &fEmoji },
        { { &mock_family_vtbl }, &fCjk },
    };
    MockFamily custFams[1] = {
        { { &mock_family_vtbl }, &fCustom },
    };
    MockCollection sysColl = { { &mock_collection_vtbl }, sysFams, 5, 1 };
    MockCollection custColl = { { &mock_collection_vtbl }, custFams, 1, 1 };
    MockFactory factory = { { &mock_factory_vtbl }, &sysColl, 1 };

    IDWriteFontFallbackBuilder *builder = NULL;
    IDWriteFontFallback *fb = NULL;
    UINT32 mapped = 0;
    FLOAT scale = 0.0f;
    const WCHAR *name;

    mock_font_vtbl.QueryInterface = mf_QI;
    mock_font_vtbl.AddRef = mf_AddRef;
    mock_font_vtbl.Release = mf_Release;
    mock_font_vtbl.IDWriteFont3_HasCharacter = mf_HasCharacter3;

    mock_family_vtbl.QueryInterface = mfam_QI;
    mock_family_vtbl.AddRef = mfam_AddRef;
    mock_family_vtbl.Release = mfam_Release;
    mock_family_vtbl.GetFirstMatchingFont = mfam_GetFirstMatchingFont;

    mock_collection_vtbl.QueryInterface = mc_QI;
    mock_collection_vtbl.AddRef = mc_AddRef;
    mock_collection_vtbl.Release = mc_Release;
    mock_collection_vtbl.FindFamilyName = mc_FindFamilyName;
    mock_collection_vtbl.GetFontFamily = mc_GetFontFamily;

    mock_factory_vtbl.AddRef = mfac_AddRef;
    mock_factory_vtbl.Release = mfac_Release;
    mock_factory_vtbl.GetSystemFontCollection = mfac_GetSystemFontCollection;

    /* Test 1: Insertion order wins even when a later mapping has an explicit collection (Win11 24H2 parity) */
    HOST_CHECK(create_fontfallback_builder(&factory.iface, &builder) == S_OK);
    if (builder)
    {
        DWRITE_UNICODE_RANGE rBase = { 'A', 'Z' };
        DWRITE_UNICODE_RANGE rOvr1 = { 0x40, 'E' };
        DWRITE_UNICODE_RANGE rOvr2 = { 'J', 'L' };
        DWRITE_UNICODE_RANGE rOvr3 = { 'U', 0x60 };
        const WCHAR *famBase[] = { L"Consolas" };
        const WCHAR *famOvr[]  = { L"Arial" };

        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rBase, 1, famBase, 1, NULL, NULL, NULL, 1.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rOvr1, 1, famOvr, 1, &sysColl.iface, NULL, NULL, 2.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rOvr2, 1, famOvr, 1, &sysColl.iface, NULL, NULL, 2.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rOvr3, 1, famOvr, 1, &sysColl.iface, NULL, NULL, 2.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
        if (fb)
        {
            const WCHAR chars[] = { 'A', 'D', 'E', 'F', 'J', 'U', 'V', 'Z' };
            size_t k;
            for (k = 0; k < ARRAY_SIZE(chars); ++k)
            {
                name = MapOne(fb, &chars[k], 1, &mapped, &scale);
                HOST_CHECK(name != NULL && !wcsicmp(name, L"Consolas") && mapped == 1 && scale == 1.0f);
            }
            IDWriteFontFallback_Release(fb);
            fb = NULL;
        }
        IDWriteFontFallbackBuilder_Release(builder);
        builder = NULL;
    }

    /* Test 2: Missing family in mapping 0 falls through to mapping 1 (both NULL collection) */
    HOST_CHECK(create_fontfallback_builder(&factory.iface, &builder) == S_OK);
    if (builder)
    {
        DWRITE_UNICODE_RANGE rAZ = { 'A', 'Z' };
        const WCHAR *famMissing[] = { L"MissingFont" };
        const WCHAR *famArial[]   = { L"Arial" };

        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rAZ, 1, famMissing, 1, NULL, NULL, NULL, 2.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rAZ, 1, famArial, 1, NULL, NULL, NULL, 3.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
        if (fb)
        {
            WCHAR text[] = { 'A', 'B' };
            name = MapOne(fb, text, 2, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"Arial") && mapped == 2 && scale == 3.0f);
            IDWriteFontFallback_Release(fb);
            fb = NULL;
        }
        IDWriteFontFallbackBuilder_Release(builder);
        builder = NULL;
    }

    /* Test 3: Missing family in NULL collection falls through to explicit custom collection (Wine layout.c:6228) */
    HOST_CHECK(create_fontfallback_builder(&factory.iface, &builder) == S_OK);
    if (builder)
    {
        DWRITE_UNICODE_RANGE rA = { 'A', 'A' };
        const WCHAR *famCustom[] = { L"CustomOnly" };

        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rA, 1, famCustom, 1, NULL, NULL, NULL, 3.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rA, 1, famCustom, 1, &custColl.iface, NULL, NULL, 5.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
        if (fb)
        {
            WCHAR ch = 'A';
            name = MapOne(fb, &ch, 1, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"CustomOnly") && mapped == 1 && scale == 5.0f);
            IDWriteFontFallback_Release(fb);
            fb = NULL;
        }
        IDWriteFontFallbackBuilder_Release(builder);
        builder = NULL;
    }

    /* Test 4: Missing glyph in mapping 0 falls through to mapping 1; covered char still uses mapping 0 */
    HOST_CHECK(create_fontfallback_builder(&factory.iface, &builder) == S_OK);
    if (builder)
    {
        DWRITE_UNICODE_RANGE rAZ = { 'A', 'Z' };
        const WCHAR *famLim[]   = { L"Limited" };
        const WCHAR *famArial[] = { L"Arial" };

        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rAZ, 1, famLim, 1, NULL, NULL, NULL, 1.5f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rAZ, 1, famArial, 1, NULL, NULL, NULL, 2.5f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
        if (fb)
        {
            WCHAR chA = 'A', chB = 'B';
            name = MapOne(fb, &chA, 1, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"Limited") && mapped == 1 && scale == 1.5f);
            name = MapOne(fb, &chB, 1, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"Arial") && mapped == 1 && scale == 2.5f);
            IDWriteFontFallback_Release(fb);
            fb = NULL;
        }
        IDWriteFontFallbackBuilder_Release(builder);
        builder = NULL;
    }

    /* Test 5: Emoji surrogate pair (U+1F600 = D83D DE00) and CJK (U+4E2D) fallthrough */
    HOST_CHECK(create_fontfallback_builder(&factory.iface, &builder) == S_OK);
    if (builder)
    {
        DWRITE_UNICODE_RANGE rEmoji = { 0x1F300, 0x1F9FF };
        DWRITE_UNICODE_RANGE rCjk   = { 0x4E00, 0x9FFF };
        const WCHAR *famMissing[] = { L"NoSuchEmoji" };
        const WCHAR *famEmoji[]   = { L"EmojiFont" };
        const WCHAR *famCjk[]     = { L"CjkFont" };

        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rEmoji, 1, famMissing, 1, NULL, NULL, NULL, 1.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rEmoji, 1, famEmoji, 1, NULL, NULL, NULL, 1.25f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rCjk, 1, famMissing, 1, NULL, NULL, NULL, 1.0f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_AddMapping(builder, &rCjk, 1, famCjk, 1, NULL, NULL, NULL, 1.5f) == S_OK);
        HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
        if (fb)
        {
            WCHAR emoji[2] = { 0xD83D, 0xDE00 };
            WCHAR cjk[1] = { 0x4E2D };
            WCHAR unmapped_ch[1] = { 0x05D0 };
            name = MapOne(fb, emoji, 2, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"EmojiFont") && mapped == 2 && scale == 1.25f);
            name = MapOne(fb, cjk, 1, &mapped, &scale);
            HOST_CHECK(name != NULL && !wcsicmp(name, L"CjkFont") && mapped == 1 && scale == 1.5f);
            name = MapOne(fb, unmapped_ch, 1, &mapped, &scale);
            HOST_CHECK(name == NULL && mapped == 1);
            IDWriteFontFallback_Release(fb);
            fb = NULL;
        }
        IDWriteFontFallbackBuilder_Release(builder);
        builder = NULL;
    }

    HOST_CHECK(sysColl.refs == 1 && custColl.refs == 1 && factory.refs == 1);
    return HOST_CHECK_DONE();
}
