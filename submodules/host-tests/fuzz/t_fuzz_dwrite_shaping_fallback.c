/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Deterministic ASan/UBSan corpus fuzzer for DirectWrite UTF-16 fallback and surrogate handling
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#define INITGUID
#define WINE_NO_TRACE_MSGS
#define WINE_NO_DEBUG_MSGS
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static unsigned short fuzz_towlower16(unsigned short c) { return (c >= 'A' && c <= 'Z') ? (unsigned short)(c + 32) : c; }
static int fuzz_wcsicmp16(const unsigned short *a, const unsigned short *b)
{
    while (*a && fuzz_towlower16(*a) == fuzz_towlower16(*b)) { ++a; ++b; }
    return (int)fuzz_towlower16(*a) - (int)fuzz_towlower16(*b);
}
static int fuzz_wcsnicmp16(const unsigned short *a, const unsigned short *b, size_t n)
{
    while (n && *a && fuzz_towlower16(*a) == fuzz_towlower16(*b)) { ++a; ++b; --n; }
    return n ? ((int)fuzz_towlower16(*a) - (int)fuzz_towlower16(*b)) : 0;
}
static unsigned short *fuzz_wcsdup16(const unsigned short *s)
{
    size_t len = 0;
    unsigned short *out;
    if (!s) return NULL;
    while (s[len]) ++len;
    out = malloc((len + 1) * sizeof(unsigned short));
    if (out) memcpy(out, s, (len + 1) * sizeof(unsigned short));
    return out;
}
static unsigned short *fuzz_wcstok_s16(unsigned short *str, const unsigned short *delim, unsigned short **ctx)
{
    (void)str; (void)delim; (void)ctx; return NULL;
}

#define wcsicmp(a, b)      fuzz_wcsicmp16((const unsigned short *)(a), (const unsigned short *)(b))
#define wcsnicmp(a, b, n)  fuzz_wcsnicmp16((const unsigned short *)(a), (const unsigned short *)(b), (n))
#define wcsdup(s)          ((WCHAR *)fuzz_wcsdup16((const unsigned short *)(s)))
#define wcstok_s(s, d, c)  ((WCHAR *)fuzz_wcstok_s16((unsigned short *)(s), (const unsigned short *)(d), (unsigned short **)(c)))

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

static ULONGLONG FuzzState = 0x517CC1B727220A95ULL;
static ULONG FuzzNext(VOID)
{
    ULONGLONG x = FuzzState;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    FuzzState = x;
    return (ULONG)((x * 0x2545F4914F6CDD1DULL) >> 32);
}

typedef struct { IDWriteFont3 iface; const WCHAR *name; UINT32 mask; LONG refs; } FuzzFont;
static HRESULT WINAPI ff_QI(IDWriteFont3 *i, REFIID r, void **o)
{
    if (IsEqualIID(r, &IID_IDWriteFont3) || IsEqualIID(r, &IID_IDWriteFont) || IsEqualIID(r, &IID_IUnknown))
    { *o = i; IDWriteFont3_AddRef(i); return S_OK; }
    *o = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI ff_AddRef(IDWriteFont3 *i) { return (ULONG)++CONTAINING_RECORD(i, FuzzFont, iface)->refs; }
static ULONG WINAPI ff_Release(IDWriteFont3 *i) { return (ULONG)--CONTAINING_RECORD(i, FuzzFont, iface)->refs; }
static BOOL WINAPI ff_HasChar(IDWriteFont3 *i, UINT32 ch)
{
    FuzzFont *f = CONTAINING_RECORD(i, FuzzFont, iface);
    return ((ch ^ f->mask) & 3) != 0;
}
static IDWriteFont3Vtbl ff_vtbl;

typedef struct { IDWriteFontFamily iface; FuzzFont *font; } FuzzFamily;
static HRESULT WINAPI fm_QI(IDWriteFontFamily *i, REFIID r, void **o) { (void)r; *o = i; return S_OK; }
static ULONG WINAPI fm_AddRef(IDWriteFontFamily *i) { (void)i; return 2; }
static ULONG WINAPI fm_Release(IDWriteFontFamily *i) { (void)i; return 1; }
static HRESULT WINAPI fm_First(IDWriteFontFamily *i, DWRITE_FONT_WEIGHT w, DWRITE_FONT_STRETCH s, DWRITE_FONT_STYLE y, IDWriteFont **out)
{
    FuzzFamily *fam = CONTAINING_RECORD(i, FuzzFamily, iface);
    (void)w; (void)s; (void)y;
    *out = (IDWriteFont *)&fam->font->iface;
    IDWriteFont3_AddRef(&fam->font->iface);
    return S_OK;
}
static IDWriteFontFamilyVtbl fm_vtbl;

typedef struct { IDWriteFontCollection iface; FuzzFamily *fams; UINT32 count; LONG refs; } FuzzColl;
static HRESULT WINAPI fc_QI(IDWriteFontCollection *i, REFIID r, void **o) { (void)r; *o = i; IDWriteFontCollection_AddRef(i); return S_OK; }
static ULONG WINAPI fc_AddRef(IDWriteFontCollection *i) { return (ULONG)++CONTAINING_RECORD(i, FuzzColl, iface)->refs; }
static ULONG WINAPI fc_Release(IDWriteFontCollection *i) { return (ULONG)--CONTAINING_RECORD(i, FuzzColl, iface)->refs; }
static HRESULT WINAPI fc_Find(IDWriteFontCollection *i, const WCHAR *n, UINT32 *idx, BOOL *ex)
{
    FuzzColl *c = CONTAINING_RECORD(i, FuzzColl, iface);
    UINT32 k;
    for (k = 0; k < c->count; ++k) if (!wcsicmp(c->fams[k].font->name, n)) { *idx = k; *ex = TRUE; return S_OK; }
    *idx = ~0u; *ex = FALSE; return S_OK;
}
static HRESULT WINAPI fc_Get(IDWriteFontCollection *i, UINT32 idx, IDWriteFontFamily **out)
{
    FuzzColl *c = CONTAINING_RECORD(i, FuzzColl, iface);
    *out = &c->fams[idx].iface; return S_OK;
}
static IDWriteFontCollectionVtbl fc_vtbl;

typedef struct { IDWriteFactory7 iface; FuzzColl *coll; LONG refs; } FuzzFac;
static ULONG WINAPI fa_AddRef(IDWriteFactory7 *i) { return (ULONG)++CONTAINING_RECORD(i, FuzzFac, iface)->refs; }
static ULONG WINAPI fa_Release(IDWriteFactory7 *i) { return (ULONG)--CONTAINING_RECORD(i, FuzzFac, iface)->refs; }
static HRESULT WINAPI fa_GetSys(IDWriteFactory7 *i, IDWriteFontCollection **c, BOOL ch)
{
    (void)ch; *c = &CONTAINING_RECORD(i, FuzzFac, iface)->coll->iface; IDWriteFontCollection_AddRef(*c); return S_OK;
}
static IDWriteFactory7Vtbl fa_vtbl;
void factory_internal_addref(IDWriteFactory7 *i) { fa_AddRef(i); }
void factory_internal_release(IDWriteFactory7 *i) { fa_Release(i); }

typedef struct { IDWriteTextAnalysisSource iface; const WCHAR *text; UINT32 len; } FuzzSrc;
static HRESULT WINAPI fs_QI(IDWriteTextAnalysisSource *i, REFIID r, void **p)
{
    if (IsEqualIID(r, &IID_IDWriteTextAnalysisSource) || IsEqualIID(r, &IID_IUnknown)) { *p = i; return S_OK; }
    *p = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI fs_AddRef(IDWriteTextAnalysisSource *i) { (void)i; return 2; }
static ULONG WINAPI fs_Release(IDWriteTextAnalysisSource *i) { (void)i; return 1; }
static HRESULT WINAPI fs_TextAt(IDWriteTextAnalysisSource *i, UINT32 pos, const WCHAR **t, UINT32 *l)
{
    FuzzSrc *s = CONTAINING_RECORD(i, FuzzSrc, iface);
    if (pos >= s->len) { *t = NULL; *l = 0; } else { *t = s->text + pos; *l = s->len - pos; }
    return S_OK;
}
static HRESULT WINAPI fs_TextBefore(IDWriteTextAnalysisSource *i, UINT32 pos, const WCHAR **t, UINT32 *l) { (void)i; (void)pos; *t = NULL; *l = 0; return S_OK; }
static DWRITE_READING_DIRECTION WINAPI fs_Dir(IDWriteTextAnalysisSource *i) { (void)i; return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; }
static HRESULT WINAPI fs_Loc(IDWriteTextAnalysisSource *i, UINT32 pos, UINT32 *l, const WCHAR **loc)
{
    FuzzSrc *s = CONTAINING_RECORD(i, FuzzSrc, iface);
    *loc = L"zh-CN"; *l = pos < s->len ? s->len - pos : 0; return S_OK;
}
static HRESULT WINAPI fs_Num(IDWriteTextAnalysisSource *i, UINT32 pos, UINT32 *l, IDWriteNumberSubstitution **sub) { (void)i; (void)pos; *sub = NULL; *l = 0; return S_OK; }
static IDWriteTextAnalysisSourceVtbl fs_vtbl = { fs_QI, fs_AddRef, fs_Release, fs_TextAt, fs_TextBefore, fs_Dir, fs_Loc, fs_Num };

int main(void)
{
    static const WCHAR Pool[] = {
        'A', 'Z', 0x0370, 0x0301, 0x4E2D, 0x9FFF,
        0xD83D, 0xDE00, 0xD800, 0xDC00, 0xDBFF, 0xDFFF,
        0xFE0F, 0x200D, 0x180B, 0x0000
    };
    FuzzFont f1 = { { &ff_vtbl }, L"FontA", 0, 1 };
    FuzzFont f2 = { { &ff_vtbl }, L"FontB", 1, 1 };
    FuzzFamily fams[2] = { { { &fm_vtbl }, &f1 }, { { &fm_vtbl }, &f2 } };
    FuzzColl coll = { { &fc_vtbl }, fams, 2, 1 };
    FuzzFac fac = { { &fa_vtbl }, &coll, 1 };
    IDWriteFontFallbackBuilder *builder = NULL;
    IDWriteFontFallback *fb = NULL;
    ULONG Iter;
    UINT32 TotalMappedFonts = 0;

    ff_vtbl.QueryInterface = ff_QI; ff_vtbl.AddRef = ff_AddRef; ff_vtbl.Release = ff_Release;
    ff_vtbl.IDWriteFont3_HasCharacter = ff_HasChar;
    fm_vtbl.QueryInterface = fm_QI; fm_vtbl.AddRef = fm_AddRef; fm_vtbl.Release = fm_Release; fm_vtbl.GetFirstMatchingFont = fm_First;
    fc_vtbl.QueryInterface = fc_QI; fc_vtbl.AddRef = fc_AddRef; fc_vtbl.Release = fc_Release; fc_vtbl.FindFamilyName = fc_Find; fc_vtbl.GetFontFamily = fc_Get;
    fa_vtbl.AddRef = fa_AddRef; fa_vtbl.Release = fa_Release; fa_vtbl.GetSystemFontCollection = fa_GetSys;

    HOST_CHECK(create_fontfallback_builder(&fac.iface, &builder) == S_OK);
    if (!builder) return HOST_CHECK_DONE();

    /* Fuzz 40 overlapping/edge/inverted/astral ranges into builder */
    for (Iter = 0; Iter < 40; ++Iter)
    {
        DWRITE_UNICODE_RANGE r;
        const WCHAR *names[3] = { L"FontA", L"FontB", L"Missing" };
        const WCHAR *chosen[1];
        r.first = FuzzNext() % 0x120000;
        r.last = FuzzNext() % 0x120000;
        chosen[0] = names[Iter % 3];
        IDWriteFontFallbackBuilder_AddMapping(builder, &r, 1, chosen, 1,
                (Iter & 1) ? &coll.iface : NULL, (Iter % 4 == 0) ? L"zh-Hans" : NULL, NULL, 1.0f);
    }

    {
        DWRITE_UNICODE_RANGE guaranteed = { 0x0020, 0x007E };
        const WCHAR *gname = L"FontA";
        IDWriteFontFallbackBuilder_AddMapping(builder, &guaranteed, 1, &gname, 1, &coll.iface, NULL, NULL, 1.0f);
    }
    HOST_CHECK(IDWriteFontFallbackBuilder_CreateFontFallback(builder, &fb) == S_OK);
    IDWriteFontFallbackBuilder_Release(builder);
    if (!fb) return HOST_CHECK_DONE();

    /* Fuzz 800 UTF-16 strings (unpaired surrogates, emoji, variation selectors, CJK, combining marks) */
    for (Iter = 0; Iter < 800; ++Iter)
    {
        WCHAR Text[24];
        UINT32 Len = 1 + (FuzzNext() % 20);
        UINT32 Pos = 0;
        UINT32 k;

        for (k = 0; k < Len; ++k)
            Text[k] = Pool[FuzzNext() % ARRAYSIZE(Pool)];

        FuzzSrc Src = { { &fs_vtbl }, Text, Len };
        while (Pos < Len)
        {
            UINT32 Mapped = 0;
            IDWriteFont *Font = NULL;
            FLOAT Scale = 0.0f;
            HRESULT hr = IDWriteFontFallback_MapCharacters(fb, &Src.iface, Pos, Len - Pos, NULL, NULL,
                    DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                    &Mapped, &Font, &Scale);
            HOST_CHECK(hr == S_OK);
            HOST_CHECK(Mapped >= 1 && Mapped <= Len - Pos);
            if (Font) { TotalMappedFonts++; IDWriteFont_Release(Font); }
            Pos += Mapped;
        }
    }

    HOST_CHECK(TotalMappedFonts > 0);
    IDWriteFontFallback_Release(fb);
    HOST_CHECK(coll.refs == 1 && fac.refs == 1 && f1.refs == 1 && f2.refs == 1);
    return HOST_CHECK_DONE();
}
