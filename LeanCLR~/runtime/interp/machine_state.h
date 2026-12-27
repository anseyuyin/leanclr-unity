#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "gc/gc_roots.h"
#include "interp_defs.h"
#include "utils/rt_span.h"

namespace leanclr
{
namespace interp
{

enum class InterpFrameRootScanMode : uint8_t
{
    InterpreterFrame,
    ExplicitObjectRoots,
    MethodArguments,
    None,
};

struct InterpFrame
{
    const metadata::RtMethodInfo* method;
    RtStackObject* eval_stack_base;
    uint32_t eval_stack_size;
    uint32_t old_eval_stack_top;
    InterpFrameRootScanMode root_scan_mode;
    const uint8_t* ip;

    void save(const uint8_t* next_ip)
    {
        ip = next_ip;
    }
};

struct MachineStateSavePoint;

class MachineState;

#if (defined(__linux__) || defined(__ANDROID__)) && (defined(__aarch64__) || defined(__x86_64__))
#define LEANCLR_MACHINE_STATE_INLINE_FASTPATH 1
static inline void* leanclr_inline_read_thread_pointer() noexcept
{
#if defined(__aarch64__)
    void* tp;
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(tp));
    return tp;
#else
    void* tp;
    __asm__ volatile("mov %%fs:0, %0" : "=r"(tp));
    return tp;
#endif
}
// Published once during MachineState::initialize() for the primary (UnityMain) thread.
extern std::atomic<void*> g_primary_thread_tp;
extern MachineState* g_primary_machine_state;
#else
#define LEANCLR_MACHINE_STATE_INLINE_FASTPATH 0
#endif

class MachineState
{
  public:
    MachineState() = default;

    static void initialize();
    // Returns the per-thread execution state (each native thread gets its own eval/frame stacks).
    static MachineState& get_global_machine_state();
    static MachineState& get_global_machine_state_slow();

    // Lazily allocates this instance's eval/frame stacks (idempotent).
    void ensure_stacks();

    void reset()
    {
        _eval_stack_top = 0;
        _frame_stack_top = 0;
    }

    uint32_t get_eval_stack_top() const
    {
        return _eval_stack_top;
    }

    void set_eval_stack_top(uint32_t new_top)
    {
        _eval_stack_top = new_top;
    }

    uint32_t get_frame_stack_top() const
    {
        return _frame_stack_top;
    }

    void set_frame_stack_top(uint32_t new_top)
    {
        _frame_stack_top = new_top;
    }

    InterpFrame* get_executing_frame_stack()
    {
        if (_frame_stack_top == 0)
        {
            return nullptr;
        }
        return _frame_stack_base + (_frame_stack_top - 1);
    }

    InterpFrame* get_calling_frame_stack()
    {
        if (_frame_stack_top <= 1)
        {
            return nullptr;
        }
        return _frame_stack_base + (_frame_stack_top - 2);
    }

    utils::Span<const InterpFrame> get_active_frames() const
    {
        return utils::Span<const InterpFrame>(_frame_stack_base, static_cast<size_t>(_frame_stack_top));
    }

    RtResult<RtStackObject*> alloc_eval_stack(uint32_t size);
    RtResult<InterpFrame*> alloc_frame_stack();
    void free_frame_stack(uint32_t old_eval_stack_top);

    RtResult<InterpFrame*> enter_frame_from_native(const metadata::RtMethodInfo* method, const RtStackObject* args);
    RtResult<InterpFrame*> enter_frame_from_interp(const metadata::RtMethodInfo* method, RtStackObject* frame_base);
    InterpFrame* leave_frame(const MachineStateSavePoint& sp, InterpFrame* frame);

    inline uint32_t enter_frame_from_icall_or_intrinsic(const metadata::RtMethodInfo* method, RtStackObject* eval_stack_base = nullptr,
                                                        uint32_t eval_stack_size = 0,
                                                        InterpFrameRootScanMode root_scan_mode = InterpFrameRootScanMode::None) noexcept
    {
        if (__builtin_expect(_exec_depth == 0, 0))
        {
            acquire_execution_mutex_slow();
        }
        _exec_depth++;
        const uint32_t old_frame_top = _frame_stack_top;
        if (_frame_stack_top < _frame_stack_size)
        {
            InterpFrame* frame = _frame_stack_base + _frame_stack_top;
            _frame_stack_top += 1;
            frame->method = method;
            frame->eval_stack_base = eval_stack_base;
            frame->eval_stack_size = eval_stack_size;
            frame->root_scan_mode = root_scan_mode;
            frame->old_eval_stack_top = _eval_stack_top;
            frame->ip = nullptr;
        }
        return old_frame_top;
    }

    inline void leave_frame_from_icall_or_intrinsic(uint32_t old_frame_top) noexcept
    {
        _frame_stack_top = old_frame_top;
        _exec_depth--;
        if (__builtin_expect(_exec_depth == 0, 0))
        {
            release_execution_mutex_slow();
        }
    }

    void visit_roots(gc::GcVisitObjectRoot visit, void* userdata) const;

    // Serializes managed execution against other native-created threads (e.g. Unity loading threads):
    // recursive per-thread guard protecting the shared MachineState stacks and GC.
    static void lock_execution() noexcept;
    static void unlock_execution() noexcept;

    // True while any thread has an ExecutionReleaseScope active (i.e. is inside native/blocking
    // code without holding the execution mutex). GC must defer collection in that window because
    // native locals are not visible as managed roots.
    static bool has_active_release_scope() noexcept;

    class ExecutionGuard
    {
      public:
        ExecutionGuard() noexcept;
        ~ExecutionGuard() noexcept;
        ExecutionGuard(const ExecutionGuard&) = delete;
        ExecutionGuard& operator=(const ExecutionGuard&) = delete;
    };

    // Temporarily releases the execution mutex while the current thread is parked in native waits
    // (poll/usleep) so other native-created threads (e.g. Unity loading threads) can enter managed code
    // using their own thread-local MachineState. The owner thread must not touch its MachineState while
    // the scope is active.
    class ExecutionReleaseScope
    {
      public:
        ExecutionReleaseScope() noexcept;
        ~ExecutionReleaseScope() noexcept;
        ExecutionReleaseScope(const ExecutionReleaseScope&) = delete;
        ExecutionReleaseScope& operator=(const ExecutionReleaseScope&) = delete;

      private:
        int32_t _saved_depth;
    };

  private:
    static void acquire_execution_mutex_slow() noexcept;
    static void release_execution_mutex_slow() noexcept;

    RtStackObject* _eval_stack_base = nullptr;
    uint32_t _eval_stack_size = 0;
    uint32_t _eval_stack_top = 0;
    InterpFrame* _frame_stack_base = nullptr;
    uint32_t _frame_stack_size = 0;
    uint32_t _frame_stack_top = 0;
    int32_t _exec_depth = 0;
};

inline MachineState& MachineState::get_global_machine_state()
{
#if LEANCLR_MACHINE_STATE_INLINE_FASTPATH
    void* tp = leanclr_inline_read_thread_pointer();
    if (__builtin_expect(g_primary_thread_tp.load(std::memory_order_acquire) == tp, 1))
    {
        return *g_primary_machine_state;
    }
#endif
    return get_global_machine_state_slow();
}

struct MachineStateSavePoint
{
    ~MachineStateSavePoint()
    {
        _machine_state->set_eval_stack_top(_old_eval_stack_top);
        _machine_state->set_frame_stack_top(_old_frame_stack_top);
    }

    explicit MachineStateSavePoint(MachineState& ms)
        : _machine_state(&ms), _old_eval_stack_top(ms.get_eval_stack_top()), _old_frame_stack_top(ms.get_frame_stack_top())
    {
    }

    MachineState* _machine_state;
    uint32_t _old_eval_stack_top;
    uint32_t _old_frame_stack_top;
};

} // namespace interp
} // namespace leanclr
