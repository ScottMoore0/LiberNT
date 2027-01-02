/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     WQL LIKE character class and range matching against Windows 11 24H2 semantics
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define COBJMACROS
#define __LIBERNT__ 1
#include <initguid.h>
#include <stdlib.h>
#include <wctype.h>
#include <windef.h>

static WCHAR *host_wcsdup(const WCHAR *src)
{
    size_t len = 0;
    WCHAR *dst;
    if (!src) return NULL;
    while (src[len]) len++;
    dst = malloc((len + 1) * sizeof(*dst));
    if (dst) memcpy(dst, src, (len + 1) * sizeof(*dst));
    return dst;
}
#define wcsdup host_wcsdup
#define wcsicmp _wcsicmp
#include "dll/win32/wbemprox/query.c"
#include <hostcheck.h>

/* Minimal link stubs for unrelated query.c helpers not exercised by eval_like/eval_strcmp */
int __cdecl ros_dbg_log(enum __wine_debug_class cls, struct __wine_debug_channel *ch, const char *name,
                        const char *fn, const int line, const char *fmt, ...)
{
    (void)cls; (void)ch; (void)name; (void)fn; (void)line; (void)fmt;
    return 1;
}
unsigned char __cdecl __wine_dbg_get_channel_flags(struct __wine_debug_channel *ch) { (void)ch; return 0; }
const char *__cdecl wine_dbg_sprintf(const char *fmt, ...) { (void)fmt; return ""; }
const char *__cdecl wine_dbgstr_wn(const WCHAR *text, int length) { (void)text; (void)length; return ""; }

struct table *grab_table(struct table *table) { return table; }
struct table *addref_table(struct table *table) { return table; }
void release_table(struct table *table) { (void)table; }
void clear_table(struct table *table) { (void)table; }
void free_columns(struct column *columns, UINT num_columns) { (void)columns; (void)num_columns; }
void free_row_values(const struct table *table, UINT row) { (void)table; (void)row; }
HRESULT parse_query(enum wbm_namespace ns, const WCHAR *str, struct view **view, struct list *mem)
{
    (void)ns; (void)str; (void)view; (void)mem;
    return E_NOTIMPL;
}
HRESULT EnumWbemClassObject_create(struct query *query, LPVOID *ppObj)
{
    (void)query; (void)ppObj;
    return E_NOTIMPL;
}
BSTR get_value_bstr(const struct table *table, UINT row, UINT column)
{
    (void)table; (void)row; (void)column;
    return NULL;
}
HRESULT get_column_index(const struct table *table, const WCHAR *name, UINT *column)
{
    (void)table; (void)name; (void)column;
    return WBEM_E_NOT_FOUND;
}
HRESULT get_value(const struct table *table, UINT row, UINT column, LONGLONG *val)
{
    (void)table; (void)row; (void)column; (void)val;
    return WBEM_E_NOT_FOUND;
}
HRESULT set_value(const struct table *table, UINT row, UINT column, LONGLONG val, CIMTYPE type)
{
    (void)table; (void)row; (void)column; (void)val; (void)type;
    return E_NOTIMPL;
}
BOOL is_selected_prop(const struct view *view, const WCHAR *name) { (void)view; (void)name; return FALSE; }
HRESULT get_method(const struct table *table, const WCHAR *name, class_method **func)
{
    (void)table; (void)name; (void)func;
    return WBEM_E_NOT_FOUND;
}
UINT get_type_size(CIMTYPE type) { (void)type; return 0; }
BOOL is_table_namespace(enum wbm_namespace ns, const WCHAR *name) { (void)ns; (void)name; return FALSE; }
BSTR WINAPI SysAllocString(const OLECHAR *str) { (void)str; return NULL; }
BSTR WINAPI SysAllocStringLen(const OLECHAR *str, UINT len) { (void)str; (void)len; return NULL; }
void WINAPI SysFreeString(BSTR str) { (void)str; }
SAFEARRAY *WINAPI SafeArrayCreateVector(VARTYPE vt, LONG lLbound, ULONG cElements)
{
    (void)vt; (void)lLbound; (void)cElements;
    return NULL;
}
HRESULT WINAPI SafeArrayPutElement(SAFEARRAY *psa, LONG *rgIndices, void *pv)
{
    (void)psa; (void)rgIndices; (void)pv;
    return E_NOTIMPL;
}
HRESULT WINAPI SafeArrayGetLBound(SAFEARRAY *psa, UINT nDim, LONG *plLbound)
{
    (void)psa; (void)nDim; (void)plLbound;
    return E_NOTIMPL;
}
HRESULT WINAPI SafeArrayGetUBound(SAFEARRAY *psa, UINT nDim, LONG *plUbound)
{
    (void)psa; (void)nDim; (void)plUbound;
    return E_NOTIMPL;
}
HRESULT WINAPI SafeArrayGetElement(SAFEARRAY *psa, LONG *rgIndices, void *pv)
{
    (void)psa; (void)rgIndices; (void)pv;
    return E_NOTIMPL;
}
HRESULT WINAPI SafeArrayDestroy(SAFEARRAY *psa) { (void)psa; return S_OK; }
HRESULT WINAPI SafeArrayGetVartype(SAFEARRAY *psa, VARTYPE *pvt) { (void)psa; (void)pvt; return E_NOTIMPL; }
UINT WINAPI SafeArrayGetDim(SAFEARRAY *psa) { (void)psa; return 0; }
BOOL WINAPI GetComputerNameW(LPWSTR buf, LPDWORD size) { (void)buf; (void)size; return FALSE; }
int WINAPI WideCharToMultiByte(UINT cp, DWORD flags, LPCWCH src, int srclen, LPSTR dst, int dstlen,
                               LPCCH def, LPBOOL used)
{
    (void)cp; (void)flags; (void)src; (void)srclen; (void)dst; (void)dstlen; (void)def; (void)used;
    return 0;
}

static void CheckLike(const WCHAR *Text, const WCHAR *Pattern, BOOL Expected, const char *Label)
{
    LONGLONG Val = -1;
    HRESULT Hr;

    HOST_CHECK_MSG(eval_like(Text, Pattern) == Expected, "%s: eval_like mismatch", Label);
    Hr = eval_strcmp(OP_LIKE, Text, Pattern, &Val);
    HOST_CHECK_MSG(Hr == S_OK && Val == (LONGLONG)Expected,
                   "%s: eval_strcmp(OP_LIKE) hr=%#x val=%lld", Label, (unsigned)Hr, (long long)Val);
}

int main(void)
{
    static const WCHAR Caption[] = L"Microsoft Windows 11 Pro";
    LONGLONG Val = -1;

    /* Exact Windows 11 24H2 WMI differential cases */
    CheckLike(Caption, L"[A-Z]%", TRUE, "uppercase range [A-Z]");
    CheckLike(Caption, L"[a-z]%", TRUE, "case-insensitive range [a-z]");
    CheckLike(Caption, L"[A=Z]%", FALSE, "equals sign is literal, not range [A=Z]");
    CheckLike(L"=abc", L"[A=Z]%", TRUE, "literal equals matches [A=Z]");
    CheckLike(Caption, L"[^0-9]%", TRUE, "negated digit range [^0-9]");
    CheckLike(Caption, L"[0-9]%", FALSE, "digit range [0-9] rejects letter");
    CheckLike(Caption, L"[Z-A]%", FALSE, "reversed range [Z-A] matches nothing");
    CheckLike(Caption, L"[M-M]%", TRUE, "single-char range [M-M]");
    CheckLike(Caption, L"[A-L]%", FALSE, "range upper boundary off-by-one [A-L]");
    CheckLike(Caption, L"[N-Z]%", FALSE, "range lower boundary off-by-one [N-Z]");
    CheckLike(Caption, L"[-M]%", TRUE, "leading hyphen literal [-M]");
    CheckLike(L"-test", L"[-M]%", TRUE, "leading hyphen matches dash");
    CheckLike(Caption, L"[M-]%", TRUE, "trailing hyphen literal [M-]");
    CheckLike(L"-test", L"[M-]%", TRUE, "trailing hyphen matches dash");
    CheckLike(Caption, L"%[0-9][0-9]%", TRUE, "adjacent digit ranges %[0-9][0-9]%");
    CheckLike(Caption, L"%[^0-9]11%", TRUE, "negated range before literal 11");
    CheckLike(Caption, L"[a-z][a-z]crosoft%", TRUE, "two lowercase ranges");
    CheckLike(Caption, L"Microsoft Windows [0-9][0-9]%", TRUE, "compound prefix + digit ranges");
    CheckLike(Caption, L"Microsoft Windows [1-2][0-9]%", TRUE, "compound prefix + [1-2][0-9]");
    CheckLike(Caption, L"Microsoft Windows [^0-9]%", FALSE, "negated digit range rejects '1'");
    CheckLike(Caption, L"Microsoft Windows [A-Z0-9]%", TRUE, "multi-range [A-Z0-9]");

    /* Edge cases: empty class, negated empty class, unclosed bracket, empty input */
    CheckLike(Caption, L"[]%", FALSE, "empty class [] matches nothing");
    CheckLike(Caption, L"[^]%", TRUE, "negated empty class [^] matches any char");
    CheckLike(Caption, L"[M%", FALSE, "unclosed bracket [M matches literal [");
    CheckLike(L"[Mabc", L"[M%", TRUE, "unclosed bracket [M matches literal '[M'");
    CheckLike(L"[a-", L"[a-", TRUE, "unclosed range [a- at end without OOB");
    CheckLike(L"", L"%", TRUE, "empty text matches %");
    CheckLike(L"", L"[a-z]", FALSE, "empty text does not match [a-z]");

    /* NULL operand guard in eval_strcmp */
    HOST_CHECK(eval_strcmp(OP_LIKE, NULL, L"[A-Z]%", &Val) == S_OK && Val == 0);
    HOST_CHECK(eval_strcmp(OP_LIKE, Caption, NULL, &Val) == S_OK && Val == 0);

    return HOST_CHECK_DONE();
}
