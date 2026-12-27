#pragma once

#include "icall_base.h"

namespace leanclr
{
namespace icalls
{

/// Single-threaded cooperative implementation of Mono's System.IOSelector (epoll/IO thread replacement).
/// IOSelector.Add registers a IOSelectorJob for a socket fd and operation; the job is executed later
/// from pump() once the fd is ready (or polled during blocking managed waits and from the frame hook).
class SystemIOSelector
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;

    /// System.IOSelector::Add(System.IntPtr, System.IOSelectorJob)
    static RtResultVoid add(intptr_t handle, vm::RtObject* job) noexcept;

    /// Cooperative single-threaded pump: polls registered IO jobs and drains the managed ThreadPool work queue.
    /// max_wait_ms is how long pump may block waiting for fd readiness (0 for a non-blocking pump).
    static void pump(int32_t max_wait_ms) noexcept;

    /// Cheap throttled pump for per-frame engine hooks.
    static void pump_frame() noexcept;

    /// Enable cooperative pumping (called once the managed network stack starts using sockets).
    static void enable_pump() noexcept;
};

} // namespace icalls
} // namespace leanclr
