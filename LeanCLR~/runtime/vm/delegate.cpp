#include "delegate.h"
#include "vm/gchandle.h"
#include <cstdio>

#include "marshal.h"
#include "rt_managed_types.h"
#include "method.h"
#include "object.h"
#include "rt_array.h"
#include "class.h"
#include "interp/eval_stack_op.h"
#include "alloc/general_allocation.h"

namespace leanclr
{
namespace vm
{

RtResultVoid Delegate::initialize()
{
    RET_VOID_OK();
}

RtResult<RtMulticastDelegate*> Delegate::create_delegate_from_reflection(RtReflectionType* delegate_type, RtObject* target,
                                                                         const metadata::RtMethodInfo* method, bool throw_on_bind) noexcept
{
    const metadata::RtTypeSig* type_sig = delegate_type->type_handle;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtClass*, delegate_klass, vm::Class::get_class_from_typesig(type_sig));
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(RtObject*, del_obj, LEANCLR_NEWOBJ_INTERNAL(delegate_klass, "Delegate::create_delegate_from_reflection"));
    RtDelegate& sub_del = reinterpret_cast<RtMulticastDelegate*>(del_obj)->dele;

    sub_del.target = target;
    bool is_vir_method = !Method::is_devirtualed(method);
    if (is_vir_method && target)
    {
        UNWRAP_OR_RET_ERR_ON_FAIL(sub_del.method, Method::get_virtual_method_impl(target, method));
        sub_del.method_is_virtual = false;
    }
    else
    {
        sub_del.method = method;
        sub_del.method_is_virtual = is_vir_method;
    }

    RET_OK(reinterpret_cast<RtMulticastDelegate*>(del_obj));
}

RtResultVoid Delegate::constructor_delegate(RtMulticastDelegate* del, RtObject* target, const metadata::RtMethodInfo* method) noexcept
{
    assert(!del->deles);
    auto& sub_del = del->dele;
    sub_del.target = target;
    sub_del.method = method;
    sub_del.method_is_virtual = false;
    RET_VOID_OK();
}

RtResult<RtMulticastDelegate*> Delegate::new_delegate(const metadata::RtClass* delelgate_type, RtObject* target, const metadata::RtMethodInfo* method) noexcept
{
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(RtObject*, del_obj, LEANCLR_NEWOBJ_INTERNAL(delelgate_type, "Delegate::new_delegate"));
    RtMulticastDelegate* del = reinterpret_cast<RtMulticastDelegate*>(del_obj);
    RET_ERR_ON_FAIL(constructor_delegate(del, target, method));
    RET_OK(del);
}

// Placeholder delegate invokers (to be implemented)
RtResultVoid Delegate::call_delegate_ctor_invoker(metadata::RtManagedMethodPointer method_pointer, const metadata::RtMethodInfo* method,
                                                  const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    RtMulticastDelegate* del_obj = interp::EvalStackOp::get_param<RtMulticastDelegate*>(params, 0);
    RtObject* target = interp::EvalStackOp::get_param<RtObject*>(params, 1);
    const metadata::RtMethodInfo* method_info = interp::EvalStackOp::get_param<const metadata::RtMethodInfo*>(params, 2);
    RET_ERR_ON_FAIL(constructor_delegate(del_obj, target, method_info));
    interp::EvalStackOp::set_return(ret, del_obj);
    RET_VOID_OK();
}

RtResultVoid Delegate::newobj_delegate_invoker(metadata::RtManagedMethodPointer method_pointer, const metadata::RtMethodInfo* method,
                                               const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    RtObject* target = interp::EvalStackOp::get_param<RtObject*>(params, 0);
    const metadata::RtMethodInfo* method_info = interp::EvalStackOp::get_param<const metadata::RtMethodInfo*>(params, 1);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(RtMulticastDelegate*, del, new_delegate(method->parent, target, method_info));
    interp::EvalStackOp::set_return(ret, del);
    RET_VOID_OK();
}

constexpr size_t MAX_DELEGATE_RESULT_OBJECT_SIZE = 1024;
static interp::RtStackObject s_tempReturnValueBuffer[MAX_DELEGATE_RESULT_OBJECT_SIZE];

static RtResultVoid invoke_delegate_with_param_count(RtMulticastDelegate* del, const metadata::RtMethodInfo* invoke_method,
                                                     int32_t delegate_param_count, interp::RtStackObject* args,
                                                     size_t ret_stack_object_size, interp::RtStackObject* ret) noexcept
{
    if (!del)
    {
        RET_ERR(RtErr::NullReference);
    }

    RtDelegate* temp_delegate_arr[1];
    RtDelegate** del_arr;
    size_t del_count;
    if (del->deles)
    {
        del_arr = Array::get_array_data_start_as<RtDelegate*>(del->deles);
        del_count = static_cast<size_t>(Array::get_array_length(del->deles));
    }
    else
    {
        temp_delegate_arr[0] = &del->dele;
        del_arr = temp_delegate_arr;
        del_count = 1;
    }

    for (size_t i = 0; i < del_count; ++i)
    {
        RtDelegate* curr_del = del_arr[i];
        if (curr_del->_delegate_trampoline != 0 && invoke_method != nullptr)
        {
            RET_ERR_ON_FAIL(Marshal::invoke_native_delegate(curr_del, invoke_method, args, s_tempReturnValueBuffer));
            continue;
        }
        const metadata::RtMethodInfo* target_method = curr_del->method;
        RtObject* target_obj = curr_del->target;
        interp::RtStackObject* final_args;
        switch (delegate_param_count - (int32_t)target_method->parameter_count)
        {
        case 0:
        {
            if (Method::is_instance(target_method))
            {
                if (!target_obj)
                {
                    RET_ERR(RtErr::NullReference);
                }
                if (Class::is_value_type(target_method->parent))
                {
                    // adjust this pointer
                    target_obj += 1;
                }
                interp::EvalStackOp::set_param(args, 0, target_obj);
                final_args = args;
            }
            else
            {
                final_args = args + 1; // Skip the first delegate parameter
            }
            break;
        }
        case 1:
        {
            assert(Method::is_instance(target_method));
            RtObject* this_obj = interp::EvalStackOp::get_param<RtObject*>(args, 1);
            if (!this_obj)
            {
                RET_ERR(RtErr::NullReference);
            }
            final_args = args + 1; // Skip the first delegate parameter
            break;
        }
        case -1:
        {
            assert(!Method::is_instance(target_method));
            interp::EvalStackOp::set_param(args, 0, target_obj);
            final_args = args;
            break;
        }
        default:
            RET_ASSERT_ERR(RtErr::ExecutionEngine);
        }
        RET_ERR_ON_FAIL(CAST_AS_NOEXCEP_INVOKE_METHOD_POINTER(target_method->invoke_method_ptr)(target_method->method_ptr, target_method, final_args,
                                                                                                s_tempReturnValueBuffer));
    }
    // If there is a return value, set it to the ret buffer
    if (ret_stack_object_size > 0)
    {
        std::memcpy(ret, s_tempReturnValueBuffer, ret_stack_object_size * sizeof(interp::RtStackObject));
    }
    RET_VOID_OK();
}

RtResultVoid Delegate::invoke_delegate_invoker(metadata::RtManagedMethodPointer method_pointer, const metadata::RtMethodInfo* method,
                                               const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    interp::RtStackObject* args = const_cast<interp::RtStackObject*>(params);
    RtMulticastDelegate* del = interp::EvalStackOp::get_param<RtMulticastDelegate*>(args, 0);
    RET_ERR_ON_FAIL(invoke_delegate_with_param_count(del, method, method->parameter_count, args, method->ret_stack_object_size, ret));
    RET_VOID_OK();
}

// Single-threaded fallback for Delegate.BeginInvoke/EndInvoke: invoke the target synchronously,
// keep the result in a side stack, then invoke the callback inline. Callbacks call EndInvoke
// during BeginInvoke to retrieve the stored result.
struct AsyncDelegateInvokeResult
{
    RtObject* async_result;
    interp::RtStackObject* result_data;
    size_t result_size;
};

constexpr size_t MAX_PENDING_ASYNC_DELEGATE_RESULTS = 64;
static AsyncDelegateInvokeResult s_async_delegate_results[MAX_PENDING_ASYNC_DELEGATE_RESULTS];
static size_t s_async_delegate_result_count = 0;

struct PendingAsyncCallback
{
    RtObject* callback;
    void* callback_root;
    RtObject* async_result;
    void* result_root;
};

constexpr int32_t MAX_PENDING_ASYNC_CALLBACKS = 128;
static PendingAsyncCallback s_pending_async_callbacks[MAX_PENDING_ASYNC_CALLBACKS];
static int32_t s_pending_async_callback_count = 0;

static bool push_pending_async_callback(RtObject* callback, RtObject* async_result) noexcept
{
    if (s_pending_async_callback_count >= MAX_PENDING_ASYNC_CALLBACKS)
    {
        return false;
    }
    PendingAsyncCallback& entry = s_pending_async_callbacks[s_pending_async_callback_count++];
    entry.callback = callback;
    entry.callback_root = vm::GCHandle::new_handle(callback, false);
    entry.async_result = async_result;
    entry.result_root = vm::GCHandle::new_handle(async_result, false);
    return true;
}

static RtResultVoid push_async_delegate_result(RtObject* async_result, const interp::RtStackObject* data, size_t size) noexcept
{
    if (s_async_delegate_result_count >= MAX_PENDING_ASYNC_DELEGATE_RESULTS)
    {
        RET_ERR(RtErr::ExecutionEngine);
    }
    AsyncDelegateInvokeResult& entry = s_async_delegate_results[s_async_delegate_result_count];
    entry.async_result = async_result;
    entry.result_size = size;
    entry.result_data = nullptr;
    if (size > 0)
    {
        entry.result_data = static_cast<interp::RtStackObject*>(alloc::GeneralAllocation::malloc(size * sizeof(interp::RtStackObject)));
        if (entry.result_data == nullptr)
        {
            RET_ERR(RtErr::OutOfMemory);
        }
        std::memcpy(entry.result_data, data, size * sizeof(interp::RtStackObject));
    }
    s_async_delegate_result_count++;
    RET_VOID_OK();
}

static bool pop_async_delegate_result(RtObject* async_result, interp::RtStackObject* ret, size_t ret_size) noexcept
{
    for (size_t i = s_async_delegate_result_count; i > 0; --i)
    {
        AsyncDelegateInvokeResult& entry = s_async_delegate_results[i - 1];
        if (entry.async_result == async_result)
        {
            if (ret_size > 0 && entry.result_data != nullptr)
            {
                size_t copy_size = entry.result_size < ret_size ? entry.result_size : ret_size;
                std::memcpy(ret, entry.result_data, copy_size * sizeof(interp::RtStackObject));
            }
            if (entry.result_data != nullptr)
            {
                alloc::GeneralAllocation::free(entry.result_data);
            }
            for (size_t j = i - 1; j + 1 < s_async_delegate_result_count; ++j)
            {
                s_async_delegate_results[j] = s_async_delegate_results[j + 1];
            }
            s_async_delegate_result_count--;
            return true;
        }
    }
    return false;
}

RtResultVoid Delegate::begin_invoke_delegate_invoker(metadata::RtManagedMethodPointer method_pointer, const metadata::RtMethodInfo* method,
                                                     const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    interp::RtStackObject* args = const_cast<interp::RtStackObject*>(params);
    RtMulticastDelegate* del = interp::EvalStackOp::get_param<RtMulticastDelegate*>(args, 0);
    if (!del)
    {
        RET_ERR(RtErr::NullReference);
    }
    if (method->parameter_count < 2)
    {
        RET_ERR(RtErr::ExecutionEngine);
    }
    // BeginInvoke signature: (delegate args..., AsyncCallback callback, object state)
    const int32_t delegate_param_count = method->parameter_count - 2;
    RtObject* callback = interp::EvalStackOp::get_param<RtObject*>(args, static_cast<size_t>(delegate_param_count) + 1);

    const metadata::RtMethodInfo* target_method = nullptr;
    if (del->deles)
    {
        RtDelegate** del_arr = Array::get_array_data_start_as<RtDelegate*>(del->deles);
        size_t del_count = static_cast<size_t>(Array::get_array_length(del->deles));
        if (del_count > 0)
        {
            target_method = del_arr[del_count - 1]->method;
        }
    }
    if (target_method == nullptr)
    {
        target_method = del->dele.method;
    }
    const size_t ret_size = target_method != nullptr ? target_method->ret_stack_object_size : 0;

    RET_ERR_ON_FAIL(
        invoke_delegate_with_param_count(del, nullptr, delegate_param_count, args, ret_size, s_tempReturnValueBuffer));

    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(RtObject*, async_result,
                                            LEANCLR_NEWOBJ_INTERNAL(Class::get_corlib_types().cls_object, "Delegate::begin_invoke"));
    RET_ERR_ON_FAIL(push_async_delegate_result(async_result, s_tempReturnValueBuffer, ret_size));
    interp::EvalStackOp::set_return(ret, async_result);

    if (callback != nullptr)
    {
        if (push_pending_async_callback(callback, async_result))
        {
            // Single-threaded async semantics: run the AsyncCallback later from the cooperative pump so callers
            // observe completion asynchronously (e.g. websocket-sharp WebSocket.ConnectAsync).
        }
        else
        {
            interp::RtStackObject callback_args[2];
            interp::EvalStackOp::set_param(callback_args, 0, callback);
            interp::EvalStackOp::set_param(callback_args, 1, async_result);
            interp::RtStackObject callback_ret[1];
            callback_ret[0].obj = nullptr;
            RET_ERR_ON_FAIL(invoke_delegate_with_param_count(reinterpret_cast<RtMulticastDelegate*>(callback), nullptr, 1, callback_args, 0,
                                                                callback_ret));
        }
    }
    RET_VOID_OK();
}

void Delegate::pump_async_callbacks() noexcept
{
    while (s_pending_async_callback_count > 0)
    {
        PendingAsyncCallback item = s_pending_async_callbacks[0];
        for (int32_t i = 0; i + 1 < s_pending_async_callback_count; ++i)
        {
            s_pending_async_callbacks[i] = s_pending_async_callbacks[i + 1];
        }
        s_pending_async_callback_count--;
        RtMulticastDelegate* cb = reinterpret_cast<RtMulticastDelegate*>(item.callback);
        interp::RtStackObject callback_args[2];
        interp::EvalStackOp::set_param(callback_args, 0, item.callback);
        interp::EvalStackOp::set_param(callback_args, 1, item.async_result);
        interp::RtStackObject callback_ret[1];
        callback_ret[0].obj = nullptr;
        RtResultVoid res = invoke_delegate_with_param_count(cb, nullptr, 1, callback_args, 0, callback_ret);
        if (res.is_err())
        {
        }
        if (item.callback_root != nullptr)
        {
            vm::GCHandle::free_handle(item.callback_root);
        }
        if (item.result_root != nullptr)
        {
            vm::GCHandle::free_handle(item.result_root);
        }
    }
}

RtResultVoid Delegate::end_invoke_delegate_invoker(metadata::RtManagedMethodPointer method_pointer, const metadata::RtMethodInfo* method,
                                                   const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    RtObject* async_result = interp::EvalStackOp::get_param<RtObject*>(params, 1);
    if (!pop_async_delegate_result(async_result, ret, method->ret_stack_object_size))
    {
        if (method->ret_stack_object_size > 0)
        {
            std::memset(ret, 0, method->ret_stack_object_size * sizeof(interp::RtStackObject));
        }
    }
    RET_VOID_OK();
}
} // namespace vm
} // namespace leanclr
