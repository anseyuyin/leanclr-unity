#include "system_threading_threadpool.h"

#include <cstdio>

#include "metadata/module_def.h"
#include "vm/class.h"
#include "vm/runtime.h"

namespace leanclr
{
namespace icalls
{
namespace
{

// Logical thread-pool sizing for a single-threaded runtime: holds echo of last Set* only.
int32_t g_min_worker = 1;
int32_t g_min_completion_port = 1;
int32_t g_max_worker = 32767;
int32_t g_max_completion_port = 1000;
} // namespace

RtResult<bool> SystemThreadingThreadPool::set_min_threads_native(int32_t worker_threads, int32_t completion_port_threads) noexcept
{
    g_min_worker = worker_threads;
    g_min_completion_port = completion_port_threads;
    RET_OK(true);
}

/// @icall: System.Threading.ThreadPool::SetMinThreadsNative(System.Int32,System.Int32)
static RtResultVoid set_min_threads_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                                   interp::RtStackObject* ret) noexcept
{
    int32_t w = EvalStackOp::get_param<int32_t>(params, 0);
    int32_t c = EvalStackOp::get_param<int32_t>(params, 1);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemThreadingThreadPool::set_min_threads_native(w, c));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

RtResult<bool> SystemThreadingThreadPool::set_max_threads_native(int32_t worker_threads, int32_t completion_port_threads) noexcept
{
    g_max_worker = worker_threads;
    g_max_completion_port = completion_port_threads;
    RET_OK(true);
}

/// @icall: System.Threading.ThreadPool::SetMaxThreadsNative(System.Int32,System.Int32)
static RtResultVoid set_max_threads_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                                   interp::RtStackObject* ret) noexcept
{
    int32_t w = EvalStackOp::get_param<int32_t>(params, 0);
    int32_t c = EvalStackOp::get_param<int32_t>(params, 1);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemThreadingThreadPool::set_max_threads_native(w, c));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

RtResultVoid SystemThreadingThreadPool::get_min_threads_native(int32_t* worker_threads, int32_t* completion_port_threads) noexcept
{
    if (worker_threads != nullptr)
        *worker_threads = g_min_worker;
    if (completion_port_threads != nullptr)
        *completion_port_threads = g_min_completion_port;
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::GetMinThreadsNative(System.Int32&,System.Int32&)
static RtResultVoid get_min_threads_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                                   interp::RtStackObject* /*ret*/) noexcept
{
    int32_t* w = EvalStackOp::get_param<int32_t*>(params, 0);
    int32_t* c = EvalStackOp::get_param<int32_t*>(params, 1);
    return SystemThreadingThreadPool::get_min_threads_native(w, c);
}

RtResultVoid SystemThreadingThreadPool::get_max_threads_native(int32_t* worker_threads, int32_t* completion_port_threads) noexcept
{
    if (worker_threads != nullptr)
        *worker_threads = g_max_worker;
    if (completion_port_threads != nullptr)
        *completion_port_threads = g_max_completion_port;
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::GetMaxThreadsNative(System.Int32&,System.Int32&)
static RtResultVoid get_max_threads_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                                   interp::RtStackObject* /*ret*/) noexcept
{
    int32_t* w = EvalStackOp::get_param<int32_t*>(params, 0);
    int32_t* c = EvalStackOp::get_param<int32_t*>(params, 1);
    return SystemThreadingThreadPool::get_max_threads_native(w, c);
}

RtResultVoid SystemThreadingThreadPool::get_available_threads_native(int32_t* worker_threads, int32_t* completion_port_threads) noexcept
{
    // Pretend the pool is idle: available == configured max (no actual parallel work).
    if (worker_threads != nullptr)
        *worker_threads = g_max_worker;
    if (completion_port_threads != nullptr)
        *completion_port_threads = g_max_completion_port;
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::GetAvailableThreadsNative(System.Int32&,System.Int32&)
static RtResultVoid get_available_threads_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                         const interp::RtStackObject* params, interp::RtStackObject* /*ret*/) noexcept
{
    int32_t* w = EvalStackOp::get_param<int32_t*>(params, 0);
    int32_t* c = EvalStackOp::get_param<int32_t*>(params, 1);
    return SystemThreadingThreadPool::get_available_threads_native(w, c);
}

RtResultVoid SystemThreadingThreadPool::initialize_vmtp(bool* enable_worker_tracking) noexcept
{
    if (enable_worker_tracking != nullptr)
    {
        *enable_worker_tracking = false;
    }
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::InitializeVMTp(System.Boolean&)
static RtResultVoid initialize_vmtp_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                            interp::RtStackObject* /*ret*/) noexcept
{
    bool* enable_worker_tracking = EvalStackOp::get_param<bool*>(params, 0);
    return SystemThreadingThreadPool::initialize_vmtp(enable_worker_tracking);
}

static int32_t s_threadpool_dispatch_depth = 0;
static constexpr int32_t kMaxThreadPoolDispatchDepth = 8;

static RtResultVoid threadpool_run_dispatch() noexcept
{
    metadata::RtModuleDef* corlib = metadata::RtModuleDef::get_corlib_module();
    if (corlib == nullptr)
    {
        RET_VOID_OK();
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtClass*, work_queue_class,
                                            corlib->get_class_by_name("System.Threading.ThreadPoolWorkQueue", false, true));
    RET_ERR_ON_FAIL(vm::Class::initialize_all(work_queue_class));
    const metadata::RtMethodInfo* dispatch_method = vm::Class::get_method_for_name(work_queue_class, "Dispatch", -1, false);
    if (dispatch_method == nullptr)
    {
        RET_VOID_OK();
    }
    interp::RtStackObject params[1] = {};
    interp::RtStackObject ret[1] = {};
    return vm::Runtime::invoke_stackobject_arguments_with_run_cctor(dispatch_method, params, ret);
}

RtResult<bool> SystemThreadingThreadPool::request_worker_thread() noexcept
{
    if (s_threadpool_dispatch_depth >= kMaxThreadPoolDispatchDepth)
    {
        RET_OK(true);
    }
    int32_t depth = s_threadpool_dispatch_depth;
    s_threadpool_dispatch_depth = depth + 1;
    RtResultVoid result = threadpool_run_dispatch();
    s_threadpool_dispatch_depth = depth;
    RET_ERR_ON_FAIL(result);
    RET_OK(true);
}

/// @icall: System.Threading.ThreadPool::RequestWorkerThread()
static RtResultVoid request_worker_thread_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                  const interp::RtStackObject* /*params*/, interp::RtStackObject* ret) noexcept
{
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemThreadingThreadPool::request_worker_thread());
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

RtResult<bool> SystemThreadingThreadPool::notify_work_item_complete() noexcept
{
    RET_OK(true);
}

/// @icall: System.Threading.ThreadPool::NotifyWorkItemComplete()
static RtResultVoid notify_work_item_complete_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                      const interp::RtStackObject* /*params*/, interp::RtStackObject* ret) noexcept
{
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemThreadingThreadPool::notify_work_item_complete());
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

RtResultVoid SystemThreadingThreadPool::notify_work_item_progress_native() noexcept
{
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::NotifyWorkItemProgressNative()
static RtResultVoid notify_work_item_progress_native_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                             const interp::RtStackObject* /*params*/, interp::RtStackObject* /*ret*/) noexcept
{
    return SystemThreadingThreadPool::notify_work_item_progress_native();
}

RtResultVoid SystemThreadingThreadPool::notify_work_item_queued() noexcept
{
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::NotifyWorkItemQueued()
static RtResultVoid notify_work_item_queued_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                    const interp::RtStackObject* /*params*/, interp::RtStackObject* /*ret*/) noexcept
{
    return SystemThreadingThreadPool::notify_work_item_queued();
}

RtResultVoid SystemThreadingThreadPool::report_thread_status(bool is_working) noexcept
{
    (void)is_working;
    RET_VOID_OK();
}

/// @icall: System.Threading.ThreadPool::ReportThreadStatus(System.Boolean)
static RtResultVoid report_thread_status_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                 const interp::RtStackObject* params, interp::RtStackObject* /*ret*/) noexcept
{
    bool is_working = EvalStackOp::get_param<bool>(params, 0);
    return SystemThreadingThreadPool::report_thread_status(is_working);
}

static vm::InternalCallEntry s_internal_call_entries_system_threading_threadpool[] = {
    {"System.Threading.ThreadPool::InitializeVMTp(System.Boolean&)", (vm::InternalCallFunction)&SystemThreadingThreadPool::initialize_vmtp,
     initialize_vmtp_invoker},
    {"System.Threading.ThreadPool::RequestWorkerThread()", (vm::InternalCallFunction)&SystemThreadingThreadPool::request_worker_thread,
     request_worker_thread_invoker},
    {"System.Threading.ThreadPool::NotifyWorkItemComplete()", (vm::InternalCallFunction)&SystemThreadingThreadPool::notify_work_item_complete,
     notify_work_item_complete_invoker},
    {"System.Threading.ThreadPool::NotifyWorkItemProgressNative()",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::notify_work_item_progress_native, notify_work_item_progress_native_invoker},
    {"System.Threading.ThreadPool::NotifyWorkItemQueued()", (vm::InternalCallFunction)&SystemThreadingThreadPool::notify_work_item_queued,
     notify_work_item_queued_invoker},
    {"System.Threading.ThreadPool::ReportThreadStatus(System.Boolean)", (vm::InternalCallFunction)&SystemThreadingThreadPool::report_thread_status,
     report_thread_status_invoker},
    {"System.Threading.ThreadPool::SetMinThreadsNative(System.Int32,System.Int32)",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::set_min_threads_native, set_min_threads_native_invoker},
    {"System.Threading.ThreadPool::SetMaxThreadsNative(System.Int32,System.Int32)",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::set_max_threads_native, set_max_threads_native_invoker},
    {"System.Threading.ThreadPool::GetMinThreadsNative(System.Int32&,System.Int32&)",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::get_min_threads_native, get_min_threads_native_invoker},
    {"System.Threading.ThreadPool::GetMaxThreadsNative(System.Int32&,System.Int32&)",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::get_max_threads_native, get_max_threads_native_invoker},
    {"System.Threading.ThreadPool::GetAvailableThreadsNative(System.Int32&,System.Int32&)",
     (vm::InternalCallFunction)&SystemThreadingThreadPool::get_available_threads_native, get_available_threads_native_invoker},
};

utils::Span<vm::InternalCallEntry> SystemThreadingThreadPool::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_system_threading_threadpool,
                                              sizeof(s_internal_call_entries_system_threading_threadpool) / sizeof(vm::InternalCallEntry));
}

} // namespace icalls
} // namespace leanclr
