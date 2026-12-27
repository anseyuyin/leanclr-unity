#pragma once

#include "icall_base.h"

namespace leanclr
{
namespace icalls
{

// System.Net.Sockets.Socket icalls (System.dll).
// Method names and parameter types mirror managed internal call signatures so CilForge can
// generate direct wrappers from icalls.json.
class SystemNetSocketsSocket
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;

    static RtResult<intptr_t> socket_icall(int32_t family, int32_t type, int32_t protocol, int32_t* error) noexcept;
    static RtResult<int32_t> available_icall(intptr_t sock, int32_t* error) noexcept;
    static RtResult<vm::RtObject*> local_end_point_icall(intptr_t sock, int32_t family, int32_t* error) noexcept;
    static RtResultVoid blocking_icall(intptr_t sock, bool block, int32_t* error) noexcept;
    static RtResult<vm::RtObject*> remote_end_point_icall(intptr_t sock, int32_t family, int32_t* error) noexcept;
    static RtResultVoid select_icall(vm::RtArray** sockets, int32_t micro_seconds, int32_t* error) noexcept;
    static RtResult<bool> poll_icall(intptr_t sock, int32_t mode, int32_t timeout, int32_t* error) noexcept;
    static RtResult<intptr_t> accept_icall(intptr_t sock, int32_t* error, bool blocking) noexcept;
    static RtResultVoid bind_icall(intptr_t sock, vm::RtObject* sa, int32_t* error) noexcept;
    static RtResultVoid listen_icall(intptr_t sock, int32_t backlog, int32_t* error) noexcept;
    static RtResultVoid connect_icall(intptr_t sock, vm::RtObject* sa, int32_t* error, bool blocking) noexcept;
    static RtResultVoid disconnect_icall(intptr_t sock, bool reuse, int32_t* error) noexcept;
    static RtResult<int32_t> receive_array_icall(intptr_t sock, void* bufarray, int32_t count, int32_t flags, int32_t* error,
                                                 bool blocking) noexcept;
    static RtResult<int32_t> receive_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, int32_t* error, bool blocking) noexcept;
    static RtResult<int32_t> receive_from_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, vm::RtObject** sockaddr,
                                                int32_t* error, bool blocking) noexcept;
    static RtResult<int32_t> send_array_icall(intptr_t sock, void* bufarray, int32_t count, int32_t flags, int32_t* error,
                                              bool blocking) noexcept;
    static RtResult<int32_t> send_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, int32_t* error, bool blocking) noexcept;
    static RtResult<int32_t> send_to_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, vm::RtObject* sa, int32_t* error,
                                           bool blocking) noexcept;
    static RtResult<bool> send_file_icall(intptr_t sock, vm::RtString* filename, vm::RtArray* pre_buffer, vm::RtArray* post_buffer,
                                          int32_t flags, int32_t* error, bool blocking) noexcept;
    static RtResult<bool> duplicate_icall(intptr_t handle, int32_t target_process_id, intptr_t* duplicate_handle, int32_t* error) noexcept;
    static RtResultVoid get_socket_option_arr_icall(intptr_t sock, int32_t level, int32_t name, vm::RtArray** byte_val,
                                                    int32_t* error) noexcept;
    static RtResultVoid get_socket_option_obj_icall(intptr_t sock, int32_t level, int32_t name, vm::RtObject** obj_val,
                                                    int32_t* error) noexcept;
    static RtResultVoid set_socket_option_icall(intptr_t sock, int32_t level, int32_t name, vm::RtObject* obj_val, vm::RtArray* byte_val,
                                                int32_t int_val, int32_t* error) noexcept;
    static RtResult<int32_t> io_control_icall(intptr_t sock, int32_t ioctl_code, vm::RtArray* input, vm::RtArray* output,
                                              int32_t* error) noexcept;
    static RtResultVoid close_icall(intptr_t sock, int32_t* error) noexcept;
    static RtResultVoid shutdown_icall(intptr_t sock, int32_t how, int32_t* error) noexcept;
    static RtResultVoid cancel_blocking_socket_operation(vm::RtObject* thread) noexcept;
    static RtResult<bool> supports_port_reuse(int32_t protocol) noexcept;
    static RtResult<bool> is_protocol_supported_internal(int32_t network_interface_component) noexcept;
};

class SystemNetSocketsSocketException
{
  public:
    static utils::Span<vm::InternalCallEntry> get_internal_call_entries() noexcept;
    static RtResult<int32_t> wsa_get_last_error_icall() noexcept;
};

} // namespace icalls
} // namespace leanclr
