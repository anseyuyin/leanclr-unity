#include "system_ioselector.h"

#include <cstdio>
#include <cstring>

#include "metadata/module_def.h"
#include "platform/rt_time.h"
#include "vm/class.h"
#include "vm/delegate.h"
#include "interp/machine_state.h"
#include "vm/field.h"
#include "vm/gchandle.h"
#include "vm/object.h"
#include "vm/runtime.h"
#include "vm/rt_array.h"
#include "icalls/system_threading_threadpool.h"

#if LEANCLR_PLATFORM_POSIX
#include <poll.h>
#include <unistd.h>
#endif

namespace leanclr
{
namespace interp
{

} // namespace interp
} // namespace leanclr

namespace leanclr
{
namespace icalls
{

namespace
{

constexpr int32_t net_sel_kMaxEntries = 256;

struct NetSelEntry
{
    vm::RtObject* job;
    void* gc_handle;
    int32_t fd;
    int32_t op; // 1 = Read, 2 = Write (System.IOOperation)
};

static NetSelEntry net_sel_entries[net_sel_kMaxEntries];
static int32_t net_sel_entry_count = 0;
static int32_t net_sel_pump_depth = 0;
static int64_t net_sel_last_frame_pump_ms = 0;
static const metadata::RtMethodInfo* net_sel_execute_work_item_method = nullptr;
static bool net_sel_pump_enabled = false;

static const metadata::RtMethodInfo* net_sel_find_execute_work_item(const metadata::RtClass* klass) noexcept
{
    if (klass == nullptr || klass->methods == nullptr)
    {
        return nullptr;
    }
    for (uint32_t i = 0; i < klass->method_count; ++i)
    {
        const metadata::RtMethodInfo* m = klass->methods[i];
        if (m != nullptr && m->name != nullptr && std::strstr(m->name, "ExecuteWorkItem") != nullptr)
        {
            return m;
        }
    }
    return nullptr;
}

static void net_sel_remove_at(int32_t index) noexcept
{
    // Preserve order of entries so pending jobs for the same fd keep FIFO ordering.
    for (int32_t i = index; i + 1 < net_sel_entry_count; ++i)
    {
        net_sel_entries[i] = net_sel_entries[i + 1];
    }
    net_sel_entry_count--;
}

static void net_sel_run_job(vm::RtObject* job) noexcept
{
    if (job == nullptr)
    {
        return;
    }
    if (net_sel_execute_work_item_method == nullptr)
    {
        metadata::RtClass* klass = const_cast<metadata::RtClass*>(job->klass);
        RtResultVoid init_res = vm::Class::initialize_all(klass);
        if (init_res.is_err())
        {
            return;
        }
        net_sel_execute_work_item_method = net_sel_find_execute_work_item(klass);
        if (net_sel_execute_work_item_method == nullptr)
        {
            return;
        }
    }
    const metadata::RtMethodInfo* method = net_sel_execute_work_item_method;
    RtResult<vm::RtObject*> res = vm::Runtime::invoke_with_run_cctor(method, job, nullptr);
    if (res.is_err())
    {
    }
}

} // namespace

RtResultVoid SystemIOSelector::add(intptr_t handle, vm::RtObject* job) noexcept
{
    if (job == nullptr)
    {
        RET_VOID_OK();
    }
    metadata::RtClass* klass = const_cast<metadata::RtClass*>(job->klass);
    RET_ERR_ON_FAIL(vm::Class::initialize_all(klass));
    int32_t op = 1;
    const metadata::RtFieldInfo* op_field = vm::Class::get_field_for_name(klass, "operation", false);
    if (op_field != nullptr)
    {
        const uint8_t* addr =
            reinterpret_cast<const uint8_t*>(job) + vm::Field::get_field_offset_includes_object_header_for_all_type(op_field);
        op = *reinterpret_cast<const int32_t*>(addr);
    }
    if (net_sel_entry_count >= net_sel_kMaxEntries)
    {
        net_sel_run_job(job);
        RET_VOID_OK();
    }
    void* gc_handle = vm::GCHandle::new_handle(job, false);
    NetSelEntry& entry = net_sel_entries[net_sel_entry_count++];
    entry.job = job;
    entry.gc_handle = gc_handle;
    entry.fd = static_cast<int32_t>(handle);
    entry.op = op;
    RET_VOID_OK();
}

void SystemIOSelector::enable_pump() noexcept
{
    net_sel_pump_enabled = true;
}

void SystemIOSelector::pump(int32_t max_wait_ms) noexcept
{
    if (!net_sel_pump_enabled)
    {
        return;
    }
    if (net_sel_pump_depth >= 8)
    {
        return;
    }
    net_sel_pump_depth++;

    // 0. Run deferred BeginInvoke callbacks (single-threaded async completion).
    vm::Delegate::pump_async_callbacks();

    // 1. Drain work items that are already queued.
    RtResult<bool> drain_res = SystemThreadingThreadPool::request_worker_thread();
    (void)drain_res;

#if LEANCLR_PLATFORM_POSIX
    // 2. Poll registered fd jobs and run the ready ones.
    int32_t ready_indices[net_sel_kMaxEntries];
    int32_t ready_count = 0;
    if (net_sel_entry_count > 0)
    {
        struct pollfd pfds[net_sel_kMaxEntries];
        const int32_t count = net_sel_entry_count;
        for (int32_t i = 0; i < count; ++i)
        {
            pfds[i].fd = net_sel_entries[i].fd;
            pfds[i].events = (net_sel_entries[i].op == 2) ? POLLOUT : POLLIN;
            pfds[i].revents = 0;
        }
        int32_t timeout_ms = max_wait_ms;
        if (timeout_ms < 0)
        {
            timeout_ms = 0;
        }
        if (timeout_ms > 10)
        {
            timeout_ms = 10;
        }
        // Release the execution mutex while waiting so native-created threads (e.g. Unity
        // loading threads) can enter managed code. Each thread has its own MachineState, so
        // the suspended frames above stay intact; we reacquire the mutex before resuming.
        int pr = 0;
        {
            interp::MachineState::ExecutionReleaseScope release_scope;
            pr = ::poll(pfds, static_cast<nfds_t>(count), timeout_ms);
        }
        if (pr > 0)
        {
            for (int32_t i = 0; i < count; ++i)
            {
                short revents = pfds[i].revents;
                if (revents == 0)
                {
                    continue;
                }
                if (net_sel_entries[i].op == 2)
                {
                    if ((revents & (POLLOUT | POLLERR | POLLHUP | POLLNVAL)) != 0)
                    {
                        ready_indices[ready_count++] = i;
                    }
                }
                else
                {
                    if ((revents & (POLLIN | POLLERR | POLLHUP | POLLNVAL)) != 0)
                    {
                        ready_indices[ready_count++] = i;
                    }
                }
            }
        }
    }
    else if (max_wait_ms > 0)
    {
        int32_t sleep_ms = max_wait_ms > 10 ? 10 : max_wait_ms;
        {
            interp::MachineState::ExecutionReleaseScope release_scope;
            ::usleep(static_cast<useconds_t>(sleep_ms * 1000));
        }
    }

    if (ready_count > 0)
    {
        vm::RtObject* ready_jobs[net_sel_kMaxEntries];
        void* ready_handles[net_sel_kMaxEntries];
        // Extract ready entries (remove from pending first; callbacks may register new jobs).
        // Indices are ascending; remove from the back to keep the remaining indices valid.
        for (int32_t k = ready_count - 1; k >= 0; --k)
        {
            int32_t idx = ready_indices[k];
            ready_jobs[k] = net_sel_entries[idx].job;
            ready_handles[k] = net_sel_entries[idx].gc_handle;
            net_sel_remove_at(idx);
        }
        // 3. Run ready jobs; each callback may queue more ThreadPool work items and register new IO jobs.
        for (int32_t k = 0; k < ready_count; ++k)
        {
            net_sel_run_job(ready_jobs[k]);
            if (ready_handles[k] != nullptr)
            {
                vm::GCHandle::free_handle(ready_handles[k]);
            }
        }
        // 4. Drain work items queued by callbacks and replay deferred async callbacks.
        RtResult<bool> drain_res2 = SystemThreadingThreadPool::request_worker_thread();
        (void)drain_res2;
        vm::Delegate::pump_async_callbacks();
    }
#else
    (void)max_wait_ms;
#endif

    net_sel_pump_depth--;
}

void SystemIOSelector::pump_frame() noexcept
{
    if (!net_sel_pump_enabled)
    {
        return;
    }
    int64_t now_ms = os::Time::get_current_time_millis();
    if (now_ms == net_sel_last_frame_pump_ms)
    {
        return;
    }
    net_sel_last_frame_pump_ms = now_ms;
    pump(0);
}

static void net_sel_add_raw(intptr_t handle, vm::RtObject* job) noexcept
{
    RtResultVoid res = SystemIOSelector::add(handle, job);
    if (res.is_err())
    {
    }
}

static RtResultVoid net_sel_add_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                        interp::RtStackObject* /*ret*/) noexcept
{
    intptr_t handle = EvalStackOp::get_param<intptr_t>(params, 0);
    vm::RtObject* job = EvalStackOp::get_param<vm::RtObject*>(params, 1);
    return SystemIOSelector::add(handle, job);
}

utils::Span<vm::InternalCallEntry> SystemIOSelector::get_internal_call_entries() noexcept
{
    static vm::InternalCallEntry s_entries_table[] = {
        {"System.IOSelector::Add(System.IntPtr,System.IOSelectorJob)", (vm::InternalCallFunction)&net_sel_add_raw, net_sel_add_invoker},
    };
    return utils::Span<vm::InternalCallEntry>(s_entries_table, sizeof(s_entries_table) / sizeof(vm::InternalCallEntry));
}

} // namespace icalls
} // namespace leanclr
