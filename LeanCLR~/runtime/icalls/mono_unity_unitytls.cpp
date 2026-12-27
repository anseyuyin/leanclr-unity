#include "mono_unity_unitytls.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "il2cpp/unityengine.h"
#include "vm/delegate.h"
#include "vm/marshal.h"

namespace leanclr
{
namespace vm
{

namespace
{

struct NetDlgErrorState
{
    uint32_t magic;
    uint32_t code;
    uint64_t reserved;
};

struct NetDlgProtocolRange
{
    uint32_t min_value;
    uint32_t max_value;
};

struct NetDlgCallbacks
{
    void* read;
    void* write;
    void* data;
};

static_assert(sizeof(NetDlgErrorState) == 16, "NetDlgErrorState size mismatch");
static_assert(sizeof(NetDlgProtocolRange) == 8, "NetDlgProtocolRange size mismatch");
static_assert(sizeof(NetDlgCallbacks) == 3 * sizeof(void*), "NetDlgCallbacks size mismatch");

static bool net_dlg_class_is(const metadata::RtClass* klass, const char* name) noexcept
{
    if (klass == nullptr || klass->name == nullptr || name == nullptr)
    {
        return false;
    }
    if (std::strcmp(klass->name, name) == 0)
    {
        return true;
    }
    size_t class_len = std::strlen(klass->name);
    size_t name_len = std::strlen(name);
    return class_len >= name_len && std::strcmp(klass->name + class_len - name_len, name) == 0;
}

static RtResult<metadata::RtNativeMethodPointer> net_dlg_to_fnptr(vm::RtDelegate* delegate) noexcept
{
    if (delegate == nullptr)
    {
        RET_OK(nullptr);
    }
    return vm::Marshal::get_function_pointer_for_delegate(delegate);
}

static RtResultVoid net_dlg_convert_callbacks(const interp::RtStackObject* slots, NetDlgCallbacks* out) noexcept
{
    out->read = nullptr;
    out->write = nullptr;
    out->data = slots[2].ptr;
    vm::RtDelegate* read_delegate = reinterpret_cast<vm::RtDelegate*>(slots[0].ptr);
    vm::RtDelegate* write_delegate = reinterpret_cast<vm::RtDelegate*>(slots[1].ptr);
    if (read_delegate != nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtNativeMethodPointer, read_ptr, net_dlg_to_fnptr(read_delegate));
        out->read = reinterpret_cast<void*>(read_ptr);
    }
    if (write_delegate != nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtNativeMethodPointer, write_ptr, net_dlg_to_fnptr(write_delegate));
        out->write = reinterpret_cast<void*>(write_ptr);
    }
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_errorstate_create(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                     interp::RtStackObject* ret) noexcept
{
    (void)args;
    using Fn = NetDlgErrorState (*)();
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    NetDlgErrorState result = fn();
    std::memcpy(ret, &result, sizeof(result));
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_errorstate_raise_error(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                           interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    uint32_t error_code = args[slot++].u32;
    using Fn = void (*)(NetDlgErrorState*, uint32_t);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(error_state, error_code);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_key_get_ref(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                               interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    void* key = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = uint64_t (*)(void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    uint64_t result = fn(key, error_state);
    ret[0].u64 = result;
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_key_parse_der(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                 interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    void* buffer = args[slot++].ptr;
    intptr_t buffer_len = args[slot++].i64;
    void* password = args[slot++].ptr;
    intptr_t password_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void* (*)(void*, intptr_t, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].ptr = fn(buffer, buffer_len, password, password_len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_key_parse_pem(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                 interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_key_parse_der(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_key_free(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                            interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* key = args[slot++].ptr;
    using Fn = void (*)(void*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(key);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509_export_der(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                    interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    uint64_t cert = args[slot++].u64;
    void* buffer = args[slot++].ptr;
    intptr_t buffer_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = intptr_t (*)(uint64_t, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].i64 = fn(cert, buffer, buffer_len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_get_ref(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                    interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    void* list = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = uint64_t (*)(void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].u64 = fn(list, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_get_x509(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                     interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    uint64_t list_ref = args[slot++].u64;
    intptr_t index = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = uint64_t (*)(uint64_t, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].u64 = fn(list_ref, index, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_create(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                   interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void* (*)(NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].ptr = fn(error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_append(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                   interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* list = args[slot++].ptr;
    uint64_t cert = args[slot++].u64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, uint64_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(list, cert, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_append_der(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                       interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* list = args[slot++].ptr;
    void* buffer = args[slot++].ptr;
    intptr_t buffer_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(list, buffer, buffer_len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509list_free(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                 interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* list = args[slot++].ptr;
    using Fn = void (*)(void*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(list);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509verify_default_ca(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                          interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    uint64_t chain = args[slot++].u64;
    void* cn = args[slot++].ptr;
    intptr_t cn_len = args[slot++].i64;
    vm::RtDelegate* cb_delegate = reinterpret_cast<vm::RtDelegate*>(args[slot++].ptr);
    void* user_data = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    void* cb_ptr = nullptr;
    if (cb_delegate != nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtNativeMethodPointer, cb, net_dlg_to_fnptr(cb_delegate));
        cb_ptr = reinterpret_cast<void*>(cb);
    }
    using Fn = uint32_t (*)(uint64_t, void*, intptr_t, void*, void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    uint32_t result = fn(chain, cn, cn_len, cb_ptr, user_data, error_state);
    ret[0].u64 = 0;
    ret[0].u32 = result;
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_x509verify_explicit_ca(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                           interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    uint64_t chain = args[slot++].u64;
    uint64_t trust_ca = args[slot++].u64;
    void* cn = args[slot++].ptr;
    intptr_t cn_len = args[slot++].i64;
    vm::RtDelegate* cb_delegate = reinterpret_cast<vm::RtDelegate*>(args[slot++].ptr);
    void* user_data = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    void* cb_ptr = nullptr;
    if (cb_delegate != nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtNativeMethodPointer, cb, net_dlg_to_fnptr(cb_delegate));
        cb_ptr = reinterpret_cast<void*>(cb);
    }
    using Fn = uint32_t (*)(uint64_t, uint64_t, void*, intptr_t, void*, void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    uint32_t result = fn(chain, trust_ca, cn, cn_len, cb_ptr, user_data, error_state);
    ret[0].u64 = 0;
    ret[0].u32 = result;
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_create_server(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                        interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    NetDlgProtocolRange range;
    std::memcpy(&range, &args[slot], sizeof(range));
    slot += 1;
    NetDlgCallbacks callbacks;
    RET_ERR_ON_FAIL(net_dlg_convert_callbacks(args + slot, &callbacks));
    slot += 3;
    uint64_t cert_chain = args[slot++].u64;
    uint64_t leaf_key = args[slot++].u64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void* (*)(NetDlgProtocolRange, NetDlgCallbacks, uint64_t, uint64_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].ptr = fn(range, callbacks, cert_chain, leaf_key, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_create_client(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                        interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    NetDlgProtocolRange range;
    std::memcpy(&range, &args[slot], sizeof(range));
    slot += 1;
    NetDlgCallbacks callbacks;
    RET_ERR_ON_FAIL(net_dlg_convert_callbacks(args + slot, &callbacks));
    slot += 3;
    void* cn = args[slot++].ptr;
    intptr_t cn_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void* (*)(NetDlgProtocolRange, NetDlgCallbacks, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].ptr = fn(range, callbacks, cn, cn_len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_server_require_client_authentication(vm::RtDelegate* delegate,
                                                                               const interp::RtStackObject* args,
                                                                               interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    uint64_t client_auth_ca = args[slot++].u64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, uint64_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(ctx, client_auth_ca, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_set_certificate_callback(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                                   interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    vm::RtDelegate* cb_delegate = reinterpret_cast<vm::RtDelegate*>(args[slot++].ptr);
    void* user_data = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    void* cb_ptr = nullptr;
    if (cb_delegate != nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtNativeMethodPointer, cb, net_dlg_to_fnptr(cb_delegate));
        cb_ptr = reinterpret_cast<void*>(cb);
    }
    using Fn = void (*)(void*, void*, void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(ctx, cb_ptr, user_data, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_set_trace_callback(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                              interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_tlsctx_set_certificate_callback(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_tlsctx_set_x509verify_callback(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                                  interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_tlsctx_set_certificate_callback(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_tlsctx_set_supported_ciphersuites(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                                     interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    void* ciphersuites = args[slot++].ptr;
    intptr_t len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(ctx, ciphersuites, len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_get_ciphersuite(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                          interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = uint32_t (*)(void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    uint32_t result = fn(ctx, error_state);
    ret[0].u64 = 0;
    ret[0].u32 = result;
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_get_protocol(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                       interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_tlsctx_get_ciphersuite(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_tlsctx_process_handshake(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                            interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_tlsctx_get_ciphersuite(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_tlsctx_read(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                               interp::RtStackObject* ret) noexcept
{
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    void* buffer = args[slot++].ptr;
    intptr_t buffer_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = intptr_t (*)(void*, void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    ret[0].i64 = fn(ctx, buffer, buffer_len, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_write(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                interp::RtStackObject* ret) noexcept
{
    return net_dlg_invoke_tlsctx_read(delegate, args, ret);
}

static RtResultVoid net_dlg_invoke_tlsctx_notify_close(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                       interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(ctx, error_state);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_tlsctx_free(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                               interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* ctx = args[slot++].ptr;
    using Fn = void (*)(void*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(ctx);
    RET_VOID_OK();
}

static RtResultVoid net_dlg_invoke_random_generate_bytes(vm::RtDelegate* delegate, const interp::RtStackObject* args,
                                                         interp::RtStackObject* ret) noexcept
{
    (void)ret;
    size_t slot = 1;
    void* buffer = args[slot++].ptr;
    intptr_t buffer_len = args[slot++].i64;
    NetDlgErrorState* error_state = reinterpret_cast<NetDlgErrorState*>(args[slot++].ptr);
    using Fn = void (*)(void*, intptr_t, NetDlgErrorState*);
    Fn fn = reinterpret_cast<Fn>(delegate->_delegate_trampoline);
    fn(buffer, buffer_len, error_state);
    RET_VOID_OK();
}

} // namespace

RtResultVoid Marshal::invoke_native_delegate(RtDelegate* delegate, const metadata::RtMethodInfo* invoke_method,
                                             interp::RtStackObject* args, interp::RtStackObject* ret) noexcept
{
    (void)invoke_method;
    if (delegate == nullptr)
    {
        RET_ERR(RtErr::NullReference);
    }
    const metadata::RtClass* klass = delegate->klass;
    if (klass != nullptr)
    {
        if (net_dlg_class_is(klass, "unitytls_errorstate_create_t"))
            return net_dlg_invoke_errorstate_create(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_errorstate_raise_error_t"))
            return net_dlg_invoke_errorstate_raise_error(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_key_get_ref_t"))
            return net_dlg_invoke_key_get_ref(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_key_parse_der_t"))
            return net_dlg_invoke_key_parse_der(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_key_parse_pem_t"))
            return net_dlg_invoke_key_parse_pem(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_key_free_t"))
            return net_dlg_invoke_key_free(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509_export_der_t"))
            return net_dlg_invoke_x509_export_der(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_get_ref_t"))
            return net_dlg_invoke_x509list_get_ref(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_get_x509_t"))
            return net_dlg_invoke_x509list_get_x509(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_create_t"))
            return net_dlg_invoke_x509list_create(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_append_t"))
            return net_dlg_invoke_x509list_append(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_append_der_t"))
            return net_dlg_invoke_x509list_append_der(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509list_free_t"))
            return net_dlg_invoke_x509list_free(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509verify_default_ca_t"))
            return net_dlg_invoke_x509verify_default_ca(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_x509verify_explicit_ca_t"))
            return net_dlg_invoke_x509verify_explicit_ca(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_create_server_t"))
            return net_dlg_invoke_tlsctx_create_server(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_create_client_t"))
            return net_dlg_invoke_tlsctx_create_client(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_server_require_client_authentication_t"))
            return net_dlg_invoke_tlsctx_server_require_client_authentication(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_set_certificate_callback_t"))
            return net_dlg_invoke_tlsctx_set_certificate_callback(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_set_trace_callback_t"))
            return net_dlg_invoke_tlsctx_set_trace_callback(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_set_x509verify_callback_t"))
            return net_dlg_invoke_tlsctx_set_x509verify_callback(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_set_supported_ciphersuites_t"))
            return net_dlg_invoke_tlsctx_set_supported_ciphersuites(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_get_ciphersuite_t"))
            return net_dlg_invoke_tlsctx_get_ciphersuite(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_get_protocol_t"))
            return net_dlg_invoke_tlsctx_get_protocol(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_process_handshake_t"))
            return net_dlg_invoke_tlsctx_process_handshake(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_read_t"))
            return net_dlg_invoke_tlsctx_read(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_write_t"))
            return net_dlg_invoke_tlsctx_write(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_notify_close_t"))
            return net_dlg_invoke_tlsctx_notify_close(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_tlsctx_free_t"))
            return net_dlg_invoke_tlsctx_free(delegate, args, ret);
        if (net_dlg_class_is(klass, "unitytls_random_generate_bytes_t"))
            return net_dlg_invoke_random_generate_bytes(delegate, args, ret);
    }
    RET_ERR(RtErr::NotSupported);
}

} // namespace vm

namespace icalls
{

RtResult<intptr_t> MonoUnityUnityTls::get_unity_tls_interface() noexcept
{
    const void* iface = il2cpp::UnityEngine::get_unitytls_interface();
    RET_OK(reinterpret_cast<intptr_t>(iface));
}

static RtResultVoid get_unity_tls_interface_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                    const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    (void)params;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(intptr_t, result, MonoUnityUnityTls::get_unity_tls_interface());
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static vm::InternalCallEntry s_internal_call_entries_mono_unity_unitytls[] = {
    {"Mono.Unity.UnityTls::GetUnityTlsInterface()", (vm::InternalCallFunction)&MonoUnityUnityTls::get_unity_tls_interface,
     get_unity_tls_interface_invoker},
};

utils::Span<vm::InternalCallEntry> MonoUnityUnityTls::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_mono_unity_unitytls,
                                              sizeof(s_internal_call_entries_mono_unity_unitytls) / sizeof(vm::InternalCallEntry));
}

} // namespace icalls
} // namespace leanclr
