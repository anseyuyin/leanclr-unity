#pragma once

#include "icall_base.h"

namespace leanclr
{
namespace icalls
{

class MonoUnityUnityTls
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;
    static RtResult<intptr_t> get_unity_tls_interface() noexcept;
};

} // namespace icalls
} // namespace leanclr
