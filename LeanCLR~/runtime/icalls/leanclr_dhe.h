#pragma once

#include "icall_base.h"

namespace leanclr
{
namespace icalls
{

class LeanCLRDhe
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;

    static RtResultVoid load_runtime_diff_text(vm::RtString* text) noexcept;
    static RtResult<bool> is_hot_module(vm::RtString* module_name) noexcept;
    static RtResult<vm::RtString*> get_stats() noexcept;
    static RtResult<vm::RtString*> get_trace() noexcept;
    static RtResultVoid reset_stats() noexcept;
};

} // namespace icalls
} // namespace leanclr
