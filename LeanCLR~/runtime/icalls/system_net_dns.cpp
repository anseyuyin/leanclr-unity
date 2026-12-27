#include "system_net_dns.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "utils/encode_conv.h"
#include "utils/string_builder.h"
#include "vm/class.h"
#include "vm/rt_array.h"
#include "vm/rt_string.h"

#if LEANCLR_PLATFORM_POSIX
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace leanclr
{
namespace icalls
{

#if LEANCLR_PLATFORM_POSIX

namespace
{

static std::string net_dns_rtstring_to_utf8(vm::RtString* str) noexcept
{
    if (str == nullptr)
    {
        return std::string();
    }
    utils::Utf8StringBuilder builder;
    utils::EncodeConv::utf16_to_utf8(vm::String::get_chars_ptr(str), static_cast<size_t>(vm::String::get_length(str)), builder);
    builder.sure_null_terminator_but_not_append();
    return std::string(builder.get_const_chars());
}

static vm::RtString* net_dns_utf8_to_rtstring(const std::string& value) noexcept
{
    return vm::String::create_string_from_utf8cstr(value.c_str());
}

static RtResult<bool> net_dns_build_host_result(vm::RtString** h_name, vm::RtArray** h_aliases, vm::RtArray** h_addr_list, const std::string& name,
                                        const std::vector<std::string>& aliases, const std::vector<std::string>& addrs) noexcept
{
    auto corlib = vm::Class::get_corlib_types();
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtArray*, aliases_arr,
        LEANCLR_NEW_SZARRAY_FROM_ELE_KLASS_INTERNAL(corlib.cls_string, static_cast<int32_t>(aliases.size()),
                                                    "icalls::SystemNetDns::net_dns_build_host_result"));
    for (size_t i = 0; i < aliases.size(); ++i)
    {
        vm::Array::set_array_data_at<vm::RtString*>(aliases_arr, static_cast<int32_t>(i), net_dns_utf8_to_rtstring(aliases[i]));
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtArray*, addrs_arr,
        LEANCLR_NEW_SZARRAY_FROM_ELE_KLASS_INTERNAL(corlib.cls_string, static_cast<int32_t>(addrs.size()),
                                                    "icalls::SystemNetDns::net_dns_build_host_result"));
    for (size_t i = 0; i < addrs.size(); ++i)
    {
        vm::Array::set_array_data_at<vm::RtString*>(addrs_arr, static_cast<int32_t>(i), net_dns_utf8_to_rtstring(addrs[i]));
    }
    if (h_name != nullptr)
    {
        *h_name = net_dns_utf8_to_rtstring(name);
    }
    if (h_aliases != nullptr)
    {
        *h_aliases = aliases_arr;
    }
    if (h_addr_list != nullptr)
    {
        *h_addr_list = addrs_arr;
    }
    RET_OK(true);
}

static std::string net_dns_addr_to_string(const struct sockaddr* sa) noexcept
{
    char buf[INET6_ADDRSTRLEN];
    if (sa->sa_family == AF_INET)
    {
        const struct sockaddr_in* sin = reinterpret_cast<const struct sockaddr_in*>(sa);
        if (::inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) != nullptr)
        {
            return std::string(buf);
        }
    }
#ifdef AF_INET6
    else if (sa->sa_family == AF_INET6)
    {
        const struct sockaddr_in6* sin6 = reinterpret_cast<const struct sockaddr_in6*>(sa);
        if (::inet_ntop(AF_INET6, &sin6->sin6_addr, buf, sizeof(buf)) != nullptr)
        {
            return std::string(buf);
        }
    }
#endif
    return std::string();
}

static bool net_dns_contains_string(const std::vector<std::string>& values, const std::string& value) noexcept
{
    for (size_t i = 0; i < values.size(); ++i)
    {
        if (values[i] == value)
        {
            return true;
        }
    }
    return false;
}

} // namespace

RtResult<bool> SystemNetDns::get_host_by_name_icall(vm::RtString* host, vm::RtString** h_name, vm::RtArray** h_aliases,
                                                 vm::RtArray** h_addr_list, int32_t hint) noexcept
{
    std::string host_str = net_dns_rtstring_to_utf8(host);
    if (host_str.empty())
    {
        RET_OK(false);
    }
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    if (hint == 1)
    {
        hints.ai_family = AF_INET;
    }
#ifdef AF_INET6
    else if (hint == 2)
    {
        hints.ai_family = AF_INET6;
    }
#endif
    hints.ai_socktype = 0;
    hints.ai_flags = AI_CANONNAME;
    struct addrinfo* res = nullptr;
    int rc = ::getaddrinfo(host_str.c_str(), nullptr, &hints, &res);
    if (rc != 0 || res == nullptr)
    {
        RET_OK(false);
    }
    std::string canonical = host_str;
    std::vector<std::string> addrs;
    for (struct addrinfo* ai = res; ai != nullptr; ai = ai->ai_next)
    {
        if (ai->ai_canonname != nullptr && canonical == host_str)
        {
            canonical = std::string(ai->ai_canonname);
        }
        std::string addr = net_dns_addr_to_string(ai->ai_addr);
        if (!addr.empty() && !net_dns_contains_string(addrs, addr))
        {
            addrs.push_back(addr);
        }
        if (addrs.size() >= 32)
        {
            break;
        }
    }
    ::freeaddrinfo(res);
    if (addrs.empty())
    {
        RET_OK(false);
    }
    std::vector<std::string> aliases;
    return net_dns_build_host_result(h_name, h_aliases, h_addr_list, canonical, aliases, addrs);
}

RtResult<bool> SystemNetDns::get_host_by_addr_icall(vm::RtString* addr, vm::RtString** h_name, vm::RtArray** h_aliases,
                                                     vm::RtArray** h_addr_list, int32_t hint) noexcept
{
    (void)hint;
    std::string addr_str = net_dns_rtstring_to_utf8(addr);
    if (addr_str.empty())
    {
        RET_OK(false);
    }
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_flags = AI_NUMERICHOST;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* res = nullptr;
    int rc = ::getaddrinfo(addr_str.c_str(), nullptr, &hints, &res);
    if (rc != 0 || res == nullptr)
    {
        RET_OK(false);
    }
    std::string name = addr_str;
    char hostbuf[NI_MAXHOST];
    if (::getnameinfo(res->ai_addr, res->ai_addrlen, hostbuf, sizeof(hostbuf), nullptr, 0, 0) == 0)
    {
        name = std::string(hostbuf);
    }
    std::vector<std::string> addrs;
    for (struct addrinfo* ai = res; ai != nullptr; ai = ai->ai_next)
    {
        std::string addr_text = net_dns_addr_to_string(ai->ai_addr);
        if (!addr_text.empty() && !net_dns_contains_string(addrs, addr_text))
        {
            addrs.push_back(addr_text);
        }
    }
    ::freeaddrinfo(res);
    if (addrs.empty())
    {
        addrs.push_back(addr_str);
    }
    std::vector<std::string> aliases;
    return net_dns_build_host_result(h_name, h_aliases, h_addr_list, name, aliases, addrs);
}

RtResult<bool> SystemNetDns::get_host_name_icall(vm::RtString** h_name) noexcept
{
    char buf[256];
    if (::gethostname(buf, sizeof(buf)) != 0)
    {
        RET_OK(false);
    }
    buf[sizeof(buf) - 1] = '\0';
    if (h_name != nullptr)
    {
        *h_name = net_dns_utf8_to_rtstring(std::string(buf));
    }
    RET_OK(true);
}

static RtResultVoid net_dns_get_host_by_name_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                   const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    vm::RtString* p0 = EvalStackOp::get_param<vm::RtString*>(params, 0);
    vm::RtString** p1 = EvalStackOp::get_param<vm::RtString**>(params, 1);
    vm::RtArray** p2 = EvalStackOp::get_param<vm::RtArray**>(params, 2);
    vm::RtArray** p3 = EvalStackOp::get_param<vm::RtArray**>(params, 3);
    int32_t p4 = EvalStackOp::get_param<int32_t>(params, 4);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetDns::get_host_by_name_icall(p0, p1, p2, p3, p4));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_dns_get_host_by_addr_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                   const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    vm::RtString* p0 = EvalStackOp::get_param<vm::RtString*>(params, 0);
    vm::RtString** p1 = EvalStackOp::get_param<vm::RtString**>(params, 1);
    vm::RtArray** p2 = EvalStackOp::get_param<vm::RtArray**>(params, 2);
    vm::RtArray** p3 = EvalStackOp::get_param<vm::RtArray**>(params, 3);
    int32_t p4 = EvalStackOp::get_param<int32_t>(params, 4);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetDns::get_host_by_addr_icall(p0, p1, p2, p3, p4));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_dns_get_host_name_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*,
                                                const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    vm::RtString** p0 = EvalStackOp::get_param<vm::RtString**>(params, 0);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetDns::get_host_name_icall(p0));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static vm::InternalCallEntry s_internal_call_entries_system_net_dns[] = {
    {"System.Net.Dns::GetHostByName_icall(System.String,System.String&,System.String[]&,System.String[]&,System.Int32)",
     (vm::InternalCallFunction)&SystemNetDns::get_host_by_name_icall, net_dns_get_host_by_name_icall_invoker},
    {"System.Net.Dns::GetHostByAddr_icall(System.String,System.String&,System.String[]&,System.String[]&,System.Int32)",
     (vm::InternalCallFunction)&SystemNetDns::get_host_by_addr_icall, net_dns_get_host_by_addr_icall_invoker},
    {"System.Net.Dns::GetHostName_icall(System.String&)", (vm::InternalCallFunction)&SystemNetDns::get_host_name_icall,
     net_dns_get_host_name_icall_invoker},
};

utils::Span<vm::InternalCallEntry> SystemNetDns::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_system_net_dns,
                                              sizeof(s_internal_call_entries_system_net_dns) / sizeof(vm::InternalCallEntry));
}

#else

RtResult<bool> SystemNetDns::get_host_by_name_icall(vm::RtString* host, vm::RtString** h_name, vm::RtArray** h_aliases,
                                                    vm::RtArray** h_addr_list, int32_t hint) noexcept
{
    (void)host;
    (void)h_name;
    (void)h_aliases;
    (void)h_addr_list;
    (void)hint;
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetDns::get_host_by_addr_icall(vm::RtString* addr, vm::RtString** h_name, vm::RtArray** h_aliases,
                                                    vm::RtArray** h_addr_list, int32_t hint) noexcept
{
    (void)addr;
    (void)h_name;
    (void)h_aliases;
    (void)h_addr_list;
    (void)hint;
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetDns::get_host_name_icall(vm::RtString** h_name) noexcept
{
    (void)h_name;
    RET_ERR(RtErr::NotImplemented);
}

utils::Span<vm::InternalCallEntry> SystemNetDns::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>();
}

#endif

} // namespace icalls
} // namespace leanclr
