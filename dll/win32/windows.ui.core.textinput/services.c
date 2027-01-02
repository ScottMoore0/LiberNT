/*
 * Copyright 2026 Alistair Leslie-Hughes
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(coreinputview);

extern const struct ICoreTextEditContextVtbl core_text_edit_context_vtbl;

struct core_text_services_manager_statics
{
    IActivationFactory IActivationFactory_iface;
    ICoreTextServicesManagerStatics ICoreTextServicesManagerStatics_iface;
    LONG ref;
};

struct core_text_services_manager
{
    ICoreTextServicesManager ICoreTextServicesManager_iface;
    LONG ref;
};

static inline struct core_text_services_manager_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct core_text_services_manager_statics, IActivationFactory_iface );
}

static inline struct core_text_services_manager *impl_from_ICoreTextServicesManager( ICoreTextServicesManager *iface )
{
    return CONTAINING_RECORD( iface, struct core_text_services_manager, ICoreTextServicesManager_iface );
}


static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct core_text_services_manager_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "xiface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_ICoreTextServicesManagerStatics ))
    {
        *out = &impl->ICoreTextServicesManagerStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct core_text_services_manager_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct core_text_services_manager_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
#ifdef __LIBERNT__
    if (!instance) return E_POINTER;
    *instance = NULL;
    return E_NOTIMPL;
#else
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return S_OK;
#endif
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};



static HRESULT WINAPI core_text_services_manager_QueryInterface( ICoreTextServicesManager *iface, REFIID iid, void **out )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ICoreTextServicesManager ))
    {
        *out = &impl->ICoreTextServicesManager_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI core_text_services_manager_AddRef( ICoreTextServicesManager *iface )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI core_text_services_manager_Release( ICoreTextServicesManager *iface )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
#ifdef __LIBERNT__
    if (!ref)
#else
    if (!impl->ref)
#endif
    {
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI core_text_services_manager_GetIids( ICoreTextServicesManager *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_GetRuntimeClassName( ICoreTextServicesManager *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_GetTrustLevel( ICoreTextServicesManager *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p not stub!\n", iface, trust_level );
    *trust_level = FullTrust;
    return S_OK;
}
static HRESULT WINAPI core_text_services_manager_get_InputLanguage( ICoreTextServicesManager *iface, ILanguage **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_add_InputLanguageChanged( ICoreTextServicesManager *iface, ITypedEventHandler_CoreTextServicesManager_IInspectable *handler, EventRegistrationToken* cookie )
{
    FIXME( "iface %p, handler %p, cookie %p stub!\n", iface, handler, cookie );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_remove_InputLanguageChanged( ICoreTextServicesManager *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p stub!\n", iface );
    return E_NOTIMPL;
}

#ifdef __LIBERNT__
#define CORE_TEXT_MAX_HANDLERS 32

struct core_text_handler_slot
{
    UINT kind;
    INT64 token;
    IUnknown *handler;
};

struct core_text_edit_context
{
    ICoreTextEditContext ICoreTextEditContext_iface;
    LONG ref;
    HSTRING name;
    CoreTextInputScope input_scope;
    boolean is_read_only;
    CoreTextInputPaneDisplayPolicy display_policy;
    boolean focused;
    CoreTextRange selection;
    INT32 text_length;
    INT64 next_token;
    struct core_text_handler_slot handlers[CORE_TEXT_MAX_HANDLERS];
};

static inline struct core_text_edit_context *impl_from_ICoreTextEditContext( ICoreTextEditContext *iface )
{
    return CONTAINING_RECORD( iface, struct core_text_edit_context, ICoreTextEditContext_iface );
}

static HRESULT edit_ctx_add_handler( struct core_text_edit_context *impl, UINT kind, IUnknown *handler,
                                     EventRegistrationToken *cookie )
{
    UINT i;

    if (!handler || !cookie) return E_POINTER;
    cookie->value = 0;

    for (i = 0; i < CORE_TEXT_MAX_HANDLERS; i++)
    {
        if (!impl->handlers[i].handler)
        {
            impl->handlers[i].kind = kind;
            impl->handlers[i].token = ++impl->next_token;
            impl->handlers[i].handler = handler;
            IUnknown_AddRef( handler );
            cookie->value = impl->handlers[i].token;
            return S_OK;
        }
    }
    return E_OUTOFMEMORY;
}

static HRESULT edit_ctx_remove_handler( struct core_text_edit_context *impl, UINT kind, EventRegistrationToken cookie )
{
    UINT i;

    if (!cookie.value) return S_OK;
    for (i = 0; i < CORE_TEXT_MAX_HANDLERS; i++)
    {
        if (impl->handlers[i].handler && impl->handlers[i].kind == kind && impl->handlers[i].token == cookie.value)
        {
            IUnknown *old = impl->handlers[i].handler;
            impl->handlers[i].handler = NULL;
            impl->handlers[i].token = 0;
            impl->handlers[i].kind = 0;
            IUnknown_Release( old );
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI edit_ctx_QueryInterface( ICoreTextEditContext *iface, REFIID iid, void **out )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ICoreTextEditContext ))
    {
        *out = &impl->ICoreTextEditContext_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI edit_ctx_AddRef( ICoreTextEditContext *iface )
{
    return InterlockedIncrement( &impl_from_ICoreTextEditContext( iface )->ref );
}

static ULONG WINAPI edit_ctx_Release( ICoreTextEditContext *iface )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    UINT i;

    if (!ref)
    {
        if (impl->name) WindowsDeleteString( impl->name );
        for (i = 0; i < CORE_TEXT_MAX_HANDLERS; i++)
        {
            if (impl->handlers[i].handler)
            {
                IUnknown_Release( impl->handlers[i].handler );
                impl->handlers[i].handler = NULL;
            }
        }
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI edit_ctx_GetIids( ICoreTextEditContext *iface, ULONG *iid_count, IID **iids )
{
    IID *out;
    (void)iface;
    if (!iid_count || !iids) return E_POINTER;
    *iid_count = 0;
    *iids = NULL;
    out = CoTaskMemAlloc( sizeof(*out) );
    if (!out) return E_OUTOFMEMORY;
    *out = IID_ICoreTextEditContext;
    *iid_count = 1;
    *iids = out;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_GetRuntimeClassName( ICoreTextEditContext *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.UI.Text.Core.CoreTextEditContext";
    (void)iface;
    if (!class_name) return E_POINTER;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI edit_ctx_GetTrustLevel( ICoreTextEditContext *iface, TrustLevel *trust_level )
{
    (void)iface;
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_get_Name( ICoreTextEditContext *iface, HSTRING *value )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->name, value );
}

static HRESULT WINAPI edit_ctx_put_Name( ICoreTextEditContext *iface, HSTRING value )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );
    HSTRING copy = NULL;
    HRESULT hr;

    hr = WindowsDuplicateString( value, &copy );
    if (FAILED(hr)) return hr;
    if (impl->name) WindowsDeleteString( impl->name );
    impl->name = copy;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_get_InputScope( ICoreTextEditContext *iface, CoreTextInputScope *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreTextEditContext( iface )->input_scope;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_put_InputScope( ICoreTextEditContext *iface, CoreTextInputScope value )
{
    impl_from_ICoreTextEditContext( iface )->input_scope = value;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_get_IsReadOnly( ICoreTextEditContext *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreTextEditContext( iface )->is_read_only;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_put_IsReadOnly( ICoreTextEditContext *iface, boolean value )
{
    impl_from_ICoreTextEditContext( iface )->is_read_only = value ? 1 : 0;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_get_InputPaneDisplayPolicy( ICoreTextEditContext *iface, CoreTextInputPaneDisplayPolicy *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreTextEditContext( iface )->display_policy;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_put_InputPaneDisplayPolicy( ICoreTextEditContext *iface, CoreTextInputPaneDisplayPolicy value )
{
    impl_from_ICoreTextEditContext( iface )->display_policy = value;
    return S_OK;
}

#define DEFINE_EDIT_CTX_EVENT(idx, name, iface_type) static HRESULT WINAPI edit_ctx_add_##name( ICoreTextEditContext *iface, iface_type *handler, EventRegistrationToken *cookie ) {     return edit_ctx_add_handler( impl_from_ICoreTextEditContext( iface ), (idx), (IUnknown *)handler, cookie ); } static HRESULT WINAPI edit_ctx_remove_##name( ICoreTextEditContext *iface, EventRegistrationToken cookie ) {     return edit_ctx_remove_handler( impl_from_ICoreTextEditContext( iface ), (idx), cookie ); }

DEFINE_EDIT_CTX_EVENT( 1, TextRequested, ITypedEventHandler_CoreTextEditContext_CoreTextTextRequestedEventArgs )
DEFINE_EDIT_CTX_EVENT( 2, SelectionRequested, ITypedEventHandler_CoreTextEditContext_CoreTextSelectionRequestedEventArgs )
DEFINE_EDIT_CTX_EVENT( 3, LayoutRequested, ITypedEventHandler_CoreTextEditContext_CoreTextLayoutRequestedEventArgs )
DEFINE_EDIT_CTX_EVENT( 4, TextUpdating, ITypedEventHandler_CoreTextEditContext_CoreTextTextUpdatingEventArgs )
DEFINE_EDIT_CTX_EVENT( 5, SelectionUpdating, ITypedEventHandler_CoreTextEditContext_CoreTextSelectionUpdatingEventArgs )
DEFINE_EDIT_CTX_EVENT( 6, FormatUpdating, ITypedEventHandler_CoreTextEditContext_CoreTextFormatUpdatingEventArgs )
DEFINE_EDIT_CTX_EVENT( 7, CompositionStarted, ITypedEventHandler_CoreTextEditContext_CoreTextCompositionStartedEventArgs )
DEFINE_EDIT_CTX_EVENT( 8, CompositionCompleted, ITypedEventHandler_CoreTextEditContext_CoreTextCompositionCompletedEventArgs )
DEFINE_EDIT_CTX_EVENT( 9, FocusRemoved, ITypedEventHandler_CoreTextEditContext_IInspectable )

static HRESULT WINAPI edit_ctx_NotifyFocusEnter( ICoreTextEditContext *iface )
{
    impl_from_ICoreTextEditContext( iface )->focused = 1;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_NotifyFocusLeave( ICoreTextEditContext *iface )
{
    impl_from_ICoreTextEditContext( iface )->focused = 0;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_NotifyTextChanged( ICoreTextEditContext *iface, CoreTextRange modified_range,
                                                  INT32 new_length, CoreTextRange new_selection )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );
    if (modified_range.StartCaretPosition < 0 || modified_range.EndCaretPosition < modified_range.StartCaretPosition || new_length < 0)
        return E_INVALIDARG;
    if (new_selection.StartCaretPosition < 0 || new_selection.EndCaretPosition < new_selection.StartCaretPosition)
        return E_INVALIDARG;
    impl->text_length = new_length;
    impl->selection = new_selection;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_NotifySelectionChanged( ICoreTextEditContext *iface, CoreTextRange selection )
{
    struct core_text_edit_context *impl = impl_from_ICoreTextEditContext( iface );
    if (selection.StartCaretPosition < 0 || selection.EndCaretPosition < selection.StartCaretPosition)
        return E_INVALIDARG;
    impl->selection = selection;
    return S_OK;
}

static HRESULT WINAPI edit_ctx_NotifyLayoutChanged( ICoreTextEditContext *iface )
{
    (void)iface;
    return S_OK;
}

const struct ICoreTextEditContextVtbl core_text_edit_context_vtbl =
{
    edit_ctx_QueryInterface,
    edit_ctx_AddRef,
    edit_ctx_Release,
    edit_ctx_GetIids,
    edit_ctx_GetRuntimeClassName,
    edit_ctx_GetTrustLevel,
    edit_ctx_get_Name,
    edit_ctx_put_Name,
    edit_ctx_get_InputScope,
    edit_ctx_put_InputScope,
    edit_ctx_get_IsReadOnly,
    edit_ctx_put_IsReadOnly,
    edit_ctx_get_InputPaneDisplayPolicy,
    edit_ctx_put_InputPaneDisplayPolicy,
    edit_ctx_add_TextRequested,
    edit_ctx_remove_TextRequested,
    edit_ctx_add_SelectionRequested,
    edit_ctx_remove_SelectionRequested,
    edit_ctx_add_LayoutRequested,
    edit_ctx_remove_LayoutRequested,
    edit_ctx_add_TextUpdating,
    edit_ctx_remove_TextUpdating,
    edit_ctx_add_SelectionUpdating,
    edit_ctx_remove_SelectionUpdating,
    edit_ctx_add_FormatUpdating,
    edit_ctx_remove_FormatUpdating,
    edit_ctx_add_CompositionStarted,
    edit_ctx_remove_CompositionStarted,
    edit_ctx_add_CompositionCompleted,
    edit_ctx_remove_CompositionCompleted,
    edit_ctx_add_FocusRemoved,
    edit_ctx_remove_FocusRemoved,
    edit_ctx_NotifyFocusEnter,
    edit_ctx_NotifyFocusLeave,
    edit_ctx_NotifyTextChanged,
    edit_ctx_NotifySelectionChanged,
    edit_ctx_NotifyLayoutChanged,
};
#endif

static HRESULT WINAPI core_text_services_manager_CreateEditContext( ICoreTextServicesManager *iface, ICoreTextEditContext **value )
{
#ifdef __LIBERNT__
    struct core_text_edit_context *ctx;

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (!(ctx = calloc( 1, sizeof(*ctx) ))) return E_OUTOFMEMORY;
    ctx->ICoreTextEditContext_iface.lpVtbl = &core_text_edit_context_vtbl;
    ctx->ref = 1;
    *value = &ctx->ICoreTextEditContext_iface;
    return S_OK;
#else
    FIXME( "iface %p out %p created\n", iface, value );
    return E_NOTIMPL;
#endif
}

static const struct ICoreTextServicesManagerVtbl core_text_services_manager_vtbl =
{
    core_text_services_manager_QueryInterface,
    core_text_services_manager_AddRef,
    core_text_services_manager_Release,
    /* IInspectable methods */
    core_text_services_manager_GetIids,
    core_text_services_manager_GetRuntimeClassName,
    core_text_services_manager_GetTrustLevel,
    /* ICoreTextServicesManager methods */
    core_text_services_manager_get_InputLanguage,
    core_text_services_manager_add_InputLanguageChanged,
    core_text_services_manager_remove_InputLanguageChanged,
    core_text_services_manager_CreateEditContext
};

DEFINE_IINSPECTABLE( core_text_services_manager_statics, ICoreTextServicesManagerStatics, struct core_text_services_manager_statics, IActivationFactory_iface )

static HRESULT WINAPI core_text_services_manager_statics_GetForCurrentView( ICoreTextServicesManagerStatics *iface, ICoreTextServicesManager **out )
{
    struct core_text_services_manager *manager;

    TRACE( "iface %p out %p\n", iface, out );

#ifdef __LIBERNT__
    if (!out) return E_POINTER;
    *out = NULL;
#endif
    if (!(manager = calloc( 1, sizeof(*manager) ))) return E_OUTOFMEMORY;

    manager->ICoreTextServicesManager_iface.lpVtbl = &core_text_services_manager_vtbl;
    manager->ref = 1;

    *out = &manager->ICoreTextServicesManager_iface;

    return S_OK;
}

static const struct ICoreTextServicesManagerStaticsVtbl core_text_services_manager_statics_vtbl =
{
    core_text_services_manager_statics_QueryInterface,
    core_text_services_manager_statics_AddRef,
    core_text_services_manager_statics_Release,
    /* IInspectable methods */
    core_text_services_manager_statics_GetIids,
    core_text_services_manager_statics_GetRuntimeClassName,
    core_text_services_manager_statics_GetTrustLevel,
    /* ICoreTextServicesManagerStatics methods */
    core_text_services_manager_statics_GetForCurrentView
};

static struct core_text_services_manager_statics core_text_services_manager_statics =
{
    {&factory_vtbl},
    {&core_text_services_manager_statics_vtbl},
    1,
};

IActivationFactory *core_text_services_manager_factory = &core_text_services_manager_statics.IActivationFactory_iface;
