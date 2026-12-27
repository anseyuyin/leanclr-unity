#pragma once

#include "icall_base.h"

namespace leanclr
{
namespace icalls
{

class SystemNetDns
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;

    static RtResult<bool> get_host_by_name_icall(vm::RtString* host, vm::RtString** h_name, vm::RtArray** h_aliases, vm::RtArray** h_addr_list,
                                                 int32_t hint) noexcept;
    static RtResult<bool> get_host_by_addr_icall(vm::RtString* addr, vm::RtString** h_name, vm::RtArray** h_aliases, vm::RtArray** h_addr_list,
                                                 int32_t hint) noexcept;
    static RtResult<bool> get_host_name_icall(vm::RtString** h_name) noexcept;
};

} // namespace icalls
} // namespace leanclr
