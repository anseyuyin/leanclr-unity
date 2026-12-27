#include "system_net_sockets_socket.h"
#include "system_ioselector.h"

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "metadata/module_def.h"
#include "vm/assembly.h"
#include "vm/class.h"
#include "vm/field.h"
#include "vm/object.h"
#include "vm/rt_array.h"
#include "vm/rt_string.h"
#include "utils/encode_conv.h"
#include "utils/string_builder.h"

#if LEANCLR_PLATFORM_POSIX
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace leanclr
{
namespace icalls
{

namespace
{

// WSA error codes expected by managed SocketException / Socket code.
constexpr int32_t net_sock_kErrSuccess = 0;
constexpr int32_t net_sock_kWsaEintr = 10004;
constexpr int32_t net_sock_kWsaEbadf = 10009;
constexpr int32_t net_sock_kWsaEacces = 10013;
constexpr int32_t net_sock_kWsaEfault = 10014;
constexpr int32_t net_sock_kWsaEinval = 10022;
constexpr int32_t net_sock_kWsaEmfile = 10024;
constexpr int32_t net_sock_kWsaEwouldblock = 10035;
constexpr int32_t net_sock_kWsaEinprogress = 10036;
constexpr int32_t net_sock_kWsaEalready = 10037;
constexpr int32_t net_sock_kWsaEnotsock = 10038;
constexpr int32_t net_sock_kWsaEdestaddrreq = 10039;
constexpr int32_t net_sock_kWsaEmsgsize = 10040;
constexpr int32_t net_sock_kWsaEnoprotoopt = 10042;
constexpr int32_t net_sock_kWsaEprotonosupport = 10043;
constexpr int32_t net_sock_kWsaEsocktnosupport = 10044;
constexpr int32_t net_sock_kWsaEopnotsupp = 10045;
constexpr int32_t net_sock_kWsaEafnosupport = 10047;
constexpr int32_t net_sock_kWsaEaddrinuse = 10048;
constexpr int32_t net_sock_kWsaEaddrnotavail = 10049;
constexpr int32_t net_sock_kWsaEnetdown = 10050;
constexpr int32_t net_sock_kWsaEnetunreach = 10051;
constexpr int32_t net_sock_kWsaEconnreset = 10054;
constexpr int32_t net_sock_kWsaEnobufs = 10055;
constexpr int32_t net_sock_kWsaEisconn = 10056;
constexpr int32_t net_sock_kWsaEnotconn = 10057;
constexpr int32_t net_sock_kWsaEshutdown = 10058;
constexpr int32_t net_sock_kWsaEtimedout = 10060;
constexpr int32_t net_sock_kWsaEconnrefused = 10061;
constexpr int32_t net_sock_kWsaEhostdown = 10064;
constexpr int32_t net_sock_kWsaEhostunreach = 10065;
constexpr int32_t net_sock_kWsaSyscallfailure = 10107;
constexpr int32_t net_sock_kWsaHostNotFound = 11001;

static thread_local int32_t net_sock_s_last_wsa_error = 0;

static void net_sock_set_error(int32_t* error, int32_t code) noexcept
{
    if (error != nullptr)
    {
        *error = code;
    }
    if (code != net_sock_kErrSuccess)
    {
        net_sock_s_last_wsa_error = code;
    }
}

static int32_t net_sock_errno_to_wsa(int32_t code) noexcept
{
    switch (code)
    {
    case 0:
        return net_sock_kErrSuccess;
    case EACCES:
        return net_sock_kWsaEacces;
#ifdef EADDRINUSE
    case EADDRINUSE:
        return net_sock_kWsaEaddrinuse;
#endif
#ifdef EAFNOSUPPORT
    case EAFNOSUPPORT:
        return net_sock_kWsaEafnosupport;
#endif
#if EAGAIN != EWOULDBLOCK
    case EAGAIN:
        return net_sock_kWsaEwouldblock;
#endif
#ifdef EALREADY
    case EALREADY:
        return net_sock_kWsaEalready;
#endif
    case EBADF:
        return net_sock_kWsaEnotsock;
#ifdef ECONNABORTED
    case ECONNABORTED:
        return net_sock_kWsaEnetdown;
#endif
#ifdef ECONNREFUSED
    case ECONNREFUSED:
        return net_sock_kWsaEconnrefused;
#endif
#ifdef ECONNRESET
    case ECONNRESET:
        return net_sock_kWsaEconnreset;
#endif
    case EFAULT:
        return net_sock_kWsaEfault;
#ifdef EHOSTUNREACH
    case EHOSTUNREACH:
        return net_sock_kWsaEhostunreach;
#endif
#ifdef EINPROGRESS
    case EINPROGRESS:
        return net_sock_kWsaEinprogress;
#endif
    case EINTR:
        return net_sock_kWsaEintr;
    case EINVAL:
        return net_sock_kWsaEinval;
#ifdef EISCONN
    case EISCONN:
        return net_sock_kWsaEisconn;
#endif
    case EMFILE:
        return net_sock_kWsaEmfile;
#ifdef EMSGSIZE
    case EMSGSIZE:
        return net_sock_kWsaEmsgsize;
#endif
#ifdef ENETUNREACH
    case ENETUNREACH:
        return net_sock_kWsaEnetunreach;
#endif
#ifdef ENOBUFS
    case ENOBUFS:
        return net_sock_kWsaEnobufs;
#endif
    case ENOMEM:
        return net_sock_kWsaEnobufs;
#ifdef ENOPROTOOPT
    case ENOPROTOOPT:
        return net_sock_kWsaEnoprotoopt;
#endif
#ifdef ENOTCONN
    case ENOTCONN:
        return net_sock_kWsaEnotconn;
#endif
#ifdef ENOTSOCK
    case ENOTSOCK:
        return net_sock_kWsaEnotsock;
#endif
    case ENOTTY:
        return net_sock_kWsaEnotsock;
#ifdef EOPNOTSUPP
    case EOPNOTSUPP:
        return net_sock_kWsaEopnotsupp;
#endif
    case EPERM:
        return net_sock_kWsaEacces;
    case EPIPE:
        return net_sock_kWsaEshutdown;
#ifdef EPROTONOSUPPORT
    case EPROTONOSUPPORT:
        return net_sock_kWsaEprotonosupport;
#endif
#ifdef ESOCKTNOSUPPORT
    case ESOCKTNOSUPPORT:
        return net_sock_kWsaEsocktnosupport;
#endif
#ifdef ETIMEDOUT
    case ETIMEDOUT:
        return net_sock_kWsaEtimedout;
#endif
#ifdef EWOULDBLOCK
    case EWOULDBLOCK:
        return net_sock_kWsaEwouldblock;
#endif
#ifdef EADDRNOTAVAIL
    case EADDRNOTAVAIL:
        return net_sock_kWsaEaddrnotavail;
#endif
    case ENOENT:
        return net_sock_kWsaEconnrefused;
#ifdef EDESTADDRREQ
    case EDESTADDRREQ:
        return net_sock_kWsaEdestaddrreq;
#endif
    case ENODEV:
        return net_sock_kWsaEnetdown;
#ifdef EHOSTDOWN
    case EHOSTDOWN:
        return net_sock_kWsaEhostdown;
#endif
#ifdef ENXIO
    case ENXIO:
        return net_sock_kWsaHostNotFound;
#endif
    default:
        return net_sock_kWsaSyscallfailure;
    }
}

#if LEANCLR_PLATFORM_POSIX

struct net_sock_SocketAddressFields
{
    metadata::RtClass* klass;
    const metadata::RtFieldInfo* buffer_field;
    const metadata::RtFieldInfo* size_field;
};

static net_sock_SocketAddressFields net_sock_s_sa_fields = {nullptr, nullptr, nullptr};

static RtResultVoid net_sock_ensure_socket_address_fields() noexcept
{
    if (net_sock_s_sa_fields.klass != nullptr)
    {
        RET_VOID_OK();
    }
    metadata::RtAssembly* assembly = vm::Assembly::find_by_name("System");
    if (assembly == nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtAssembly*, loaded, vm::Assembly::load_by_name("System"));
        assembly = loaded;
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtClass*, klass, assembly->mod->get_class_by_name2("System.Net", "SocketAddress", false, false));
    RET_ERR_ON_FAIL(vm::Class::initialize_all(klass));
    const metadata::RtFieldInfo* buffer_field = vm::Class::get_field_for_name(klass, "m_Buffer", false);
    const metadata::RtFieldInfo* size_field = vm::Class::get_field_for_name(klass, "m_Size", false);
    if (buffer_field == nullptr || size_field == nullptr)
    {
        RET_ERR(RtErr::BadImageFormat);
    }
    net_sock_s_sa_fields.klass = klass;
    net_sock_s_sa_fields.buffer_field = buffer_field;
    net_sock_s_sa_fields.size_field = size_field;
    RET_VOID_OK();
}

static uint8_t* net_sock_instance_field_address(vm::RtObject* obj, const metadata::RtFieldInfo* field) noexcept
{
    return reinterpret_cast<uint8_t*>(obj) + vm::Field::get_field_offset_includes_object_header_for_all_type(field);
}

static int32_t net_sock_read_socket_address(vm::RtObject* sa_obj, uint8_t* out_buf, int32_t capacity) noexcept
{
    if (sa_obj == nullptr)
    {
        return -1;
    }
    RtResultVoid fields_res = net_sock_ensure_socket_address_fields();
    if (fields_res.is_err())
    {
        return -1;
    }
    int32_t declared_size = *reinterpret_cast<int32_t*>(net_sock_instance_field_address(sa_obj, net_sock_s_sa_fields.size_field));
    vm::RtObject* buffer_obj = *reinterpret_cast<vm::RtObject**>(net_sock_instance_field_address(sa_obj, net_sock_s_sa_fields.buffer_field));
    if (buffer_obj == nullptr)
    {
        return -1;
    }
    vm::RtArray* buffer = reinterpret_cast<vm::RtArray*>(buffer_obj);
    int32_t buffer_len = vm::Array::get_array_length(buffer);
    int32_t copy_len = declared_size;
    if (copy_len > buffer_len)
    {
        copy_len = buffer_len;
    }
    if (copy_len > capacity)
    {
        copy_len = capacity;
    }
    if (copy_len <= 0)
    {
        return -1;
    }
    std::memcpy(out_buf, vm::Array::get_array_data_start_as<uint8_t>(buffer), static_cast<size_t>(copy_len));
    return copy_len;
}

static RtResult<vm::RtObject*> net_sock_create_socket_address(const uint8_t* data, int32_t len) noexcept
{
    RET_ERR_ON_FAIL(net_sock_ensure_socket_address_fields());
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtArray*, buffer,
        LEANCLR_NEW_SZARRAY_FROM_ELE_KLASS_INTERNAL(vm::Class::get_corlib_types().cls_byte, len,
                                                    "icalls::SystemNetSocketsSocket::net_sock_create_socket_address"));
    std::memcpy(vm::Array::get_array_data_start_as<uint8_t>(buffer), data, static_cast<size_t>(len));
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtObject*, sa_obj,
        LEANCLR_NEWOBJ_INTERNAL(net_sock_s_sa_fields.klass, "icalls::SystemNetSocketsSocket::net_sock_create_socket_address"));
    *reinterpret_cast<vm::RtObject**>(net_sock_instance_field_address(sa_obj, net_sock_s_sa_fields.buffer_field)) = reinterpret_cast<vm::RtObject*>(buffer);
    *reinterpret_cast<int32_t*>(net_sock_instance_field_address(sa_obj, net_sock_s_sa_fields.size_field)) = len;
    RET_OK(sa_obj);
}

static int32_t net_sock_native_family(int32_t family) noexcept
{
    switch (family)
    {
    case 0:
        return AF_UNSPEC;
    case 1:
        return AF_UNIX;
    case 2:
        return AF_INET;
    default:
        break;
    }
#ifdef AF_INET6
    if (family == 23)
    {
        return AF_INET6;
    }
#endif
    return -1;
}

static int32_t net_sock_native_socket_type(int32_t type) noexcept
{
    switch (type)
    {
    case 1:
        return SOCK_STREAM;
    case 2:
        return SOCK_DGRAM;
    case 3:
        return SOCK_RAW;
    case 5:
        return SOCK_SEQPACKET;
    default:
        break;
    }
#ifdef SOCK_RDM
    if (type == 4)
    {
        return SOCK_RDM;
    }
#endif
    return -1;
}

static int32_t net_sock_native_protocol(int32_t protocol) noexcept
{
    switch (protocol)
    {
    case 0:
    case 1:
    case 6:
    case 17:
    case 41:
    case 58:
        return protocol;
    default:
        return 0;
    }
}

static int32_t net_sock_native_flags(int32_t flags) noexcept
{
    int32_t result = 0;
    if ((flags & 1) != 0)
    {
        result |= MSG_OOB;
    }
    if ((flags & 2) != 0)
    {
        result |= MSG_PEEK;
    }
    if ((flags & 4) != 0)
    {
        result |= MSG_DONTROUTE;
    }
    return result;
}

static std::string net_sock_rtstring_to_utf8(vm::RtString* str) noexcept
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

struct net_sock_ManagedWSABUF
{
    int32_t len;
    void* buf;
};

} // namespace

RtResult<intptr_t> SystemNetSocketsSocket::socket_icall(int32_t family, int32_t type, int32_t protocol, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    int32_t nf = net_sock_native_family(family);
    if (nf < 0)
    {
        net_sock_set_error(error, net_sock_kWsaEafnosupport);
        RET_OK(-1);
    }
    int32_t nt = net_sock_native_socket_type(type);
    if (nt < 0)
    {
        net_sock_set_error(error, net_sock_kWsaEsocktnosupport);
        RET_OK(-1);
    }
    int32_t np = net_sock_native_protocol(protocol);
    int fd = ::socket(nf, nt, np);
    if (fd < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(-1);
    }
    RET_OK(static_cast<intptr_t>(fd));
}

RtResult<int32_t> SystemNetSocketsSocket::available_icall(intptr_t sock, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    int avail = 0;
    int fd = static_cast<int>(sock);
    if (::ioctl(fd, FIONREAD, &avail) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(0);
    }
    RET_OK(avail);
}

RtResult<vm::RtObject*> SystemNetSocketsSocket::local_end_point_icall(intptr_t sock, int32_t family, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    struct sockaddr_storage addr;
    std::memset(&addr, 0, sizeof(addr));
    socklen_t len = sizeof(addr);
    if (::getsockname(static_cast<int>(sock), reinterpret_cast<struct sockaddr*>(&addr), &len) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(nullptr);
    }
    net_sock_set_error(error, net_sock_kErrSuccess);
    return net_sock_create_socket_address(reinterpret_cast<const uint8_t*>(&addr), static_cast<int32_t>(len));
}

RtResult<vm::RtObject*> SystemNetSocketsSocket::remote_end_point_icall(intptr_t sock, int32_t family, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    struct sockaddr_storage addr;
    std::memset(&addr, 0, sizeof(addr));
    socklen_t len = sizeof(addr);
    if (::getpeername(static_cast<int>(sock), reinterpret_cast<struct sockaddr*>(&addr), &len) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(nullptr);
    }
    net_sock_set_error(error, net_sock_kErrSuccess);
    return net_sock_create_socket_address(reinterpret_cast<const uint8_t*>(&addr), static_cast<int32_t>(len));
}

RtResultVoid SystemNetSocketsSocket::blocking_icall(intptr_t sock, bool block, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    int fd = static_cast<int>(sock);
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_VOID_OK();
    }
    if (block)
    {
        flags &= ~O_NONBLOCK;
    }
    else
    {
        flags |= O_NONBLOCK;
    }
    if (::fcntl(fd, F_SETFL, flags) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
    }
    RET_VOID_OK();
}

namespace
{

struct net_sock_SocketHandleFields
{
    const metadata::RtFieldInfo* handle_field;
    const metadata::RtFieldInfo* safe_handle_handle_field;
};

static net_sock_SocketHandleFields net_sock_s_socket_fields = {nullptr, nullptr};

static RtResultVoid net_sock_ensure_socket_fields() noexcept
{
    if (net_sock_s_socket_fields.handle_field != nullptr && net_sock_s_socket_fields.safe_handle_handle_field != nullptr)
    {
        RET_VOID_OK();
    }
    metadata::RtAssembly* assembly = vm::Assembly::find_by_name("System");
    if (assembly == nullptr)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtAssembly*, loaded, vm::Assembly::load_by_name("System"));
        assembly = loaded;
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtClass*, socket_class,
                                            assembly->mod->get_class_by_name2("System.Net.Sockets", "Socket", false, false));
    RET_ERR_ON_FAIL(vm::Class::initialize_all(socket_class));
    const metadata::RtFieldInfo* handle_field = vm::Class::get_field_for_name(socket_class, "m_Handle", false);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtClass*, safe_handle_class,
                                            assembly->mod->get_class_by_name2("System.Net.Sockets", "SafeSocketHandle", false, false));
    RET_ERR_ON_FAIL(vm::Class::initialize_all(safe_handle_class));
    const metadata::RtFieldInfo* safe_handle_handle_field = vm::Class::get_field_for_name(safe_handle_class, "handle", true);
    if (handle_field == nullptr || safe_handle_handle_field == nullptr)
    {
        RET_ERR(RtErr::BadImageFormat);
    }
    net_sock_s_socket_fields.handle_field = handle_field;
    net_sock_s_socket_fields.safe_handle_handle_field = safe_handle_handle_field;
    RET_VOID_OK();
}

static bool net_sock_valid_socket(intptr_t sock) noexcept
{
    return sock >= 0 && sock <= 0x7FFFFFFF;
}

static intptr_t net_sock_get_socket_fd_from_object(vm::RtObject* socket_obj) noexcept
{
    if (socket_obj == nullptr || net_sock_s_socket_fields.handle_field == nullptr)
    {
        return -1;
    }
    vm::RtObject* safe_handle = *reinterpret_cast<vm::RtObject**>(net_sock_instance_field_address(socket_obj, net_sock_s_socket_fields.handle_field));
    if (safe_handle == nullptr)
    {
        return -1;
    }
    return *reinterpret_cast<intptr_t*>(net_sock_instance_field_address(safe_handle, net_sock_s_socket_fields.safe_handle_handle_field));
}

static bool net_sock_parse_socket_address(const uint8_t* buf, int32_t len, struct sockaddr_storage* out, socklen_t* out_len) noexcept
{
    if (buf == nullptr || len < 2)
    {
        return false;
    }
    int32_t family = static_cast<int32_t>(buf[0]) | (static_cast<int32_t>(buf[1]) << 8);
    std::memset(out, 0, sizeof(struct sockaddr_storage));
    if (family == 2)
    {
        if (len < 8)
        {
            return false;
        }
        struct sockaddr_in* sin = reinterpret_cast<struct sockaddr_in*>(out);
        sin->sin_family = AF_INET;
        std::memcpy(&sin->sin_port, buf + 2, 2);
        std::memcpy(&sin->sin_addr, buf + 4, 4);
        *out_len = sizeof(struct sockaddr_in);
        return true;
    }
#ifdef AF_INET6
    if (family == 23)
    {
        if (len < 28)
        {
            return false;
        }
        struct sockaddr_in6* sin6 = reinterpret_cast<struct sockaddr_in6*>(out);
        sin6->sin6_family = AF_INET6;
        std::memcpy(&sin6->sin6_port, buf + 2, 2);
        std::memcpy(&sin6->sin6_flowinfo, buf + 4, 4);
        std::memcpy(&sin6->sin6_addr, buf + 8, 16);
        std::memcpy(&sin6->sin6_scope_id, buf + 24, 4);
        *out_len = sizeof(struct sockaddr_in6);
        return true;
    }
#endif
    if (family == 1)
    {
        struct sockaddr_un* sun = reinterpret_cast<struct sockaddr_un*>(out);
        sun->sun_family = AF_UNIX;
        int32_t path_len = len - 2;
        if (path_len > static_cast<int32_t>(sizeof(sun->sun_path)))
        {
            path_len = static_cast<int32_t>(sizeof(sun->sun_path));
        }
        if (path_len > 0)
        {
            std::memcpy(sun->sun_path, buf + 2, static_cast<size_t>(path_len));
        }
        *out_len = static_cast<socklen_t>(offsetof(struct sockaddr_un, sun_path) + path_len);
        return true;
    }
    return false;
}

static RtResult<vm::RtObject*> net_sock_create_socket_address_from_native(const struct sockaddr* sa) noexcept
{
    if (sa == nullptr)
    {
        RET_OK(nullptr);
    }
    if (sa->sa_family == AF_INET)
    {
        uint8_t buf[16];
        std::memset(buf, 0, sizeof(buf));
        buf[0] = 2;
        buf[1] = 0;
        const struct sockaddr_in* sin = reinterpret_cast<const struct sockaddr_in*>(sa);
        std::memcpy(buf + 2, &sin->sin_port, 2);
        std::memcpy(buf + 4, &sin->sin_addr, 4);
        return net_sock_create_socket_address(buf, 16);
    }
#ifdef AF_INET6
    if (sa->sa_family == AF_INET6)
    {
        uint8_t buf[28];
        std::memset(buf, 0, sizeof(buf));
        buf[0] = 23;
        buf[1] = 0;
        const struct sockaddr_in6* sin6 = reinterpret_cast<const struct sockaddr_in6*>(sa);
        std::memcpy(buf + 2, &sin6->sin6_port, 2);
        std::memcpy(buf + 4, &sin6->sin6_flowinfo, 4);
        std::memcpy(buf + 8, &sin6->sin6_addr, 16);
        std::memcpy(buf + 24, &sin6->sin6_scope_id, 4);
        return net_sock_create_socket_address(buf, 28);
    }
#endif
    if (sa->sa_family == AF_UNIX)
    {
        const struct sockaddr_un* sun = reinterpret_cast<const struct sockaddr_un*>(sa);
        int32_t path_len = 0;
        while (path_len < static_cast<int32_t>(sizeof(sun->sun_path)) && sun->sun_path[path_len] != '\0')
        {
            ++path_len;
        }
        uint8_t buf[2 + sizeof(sun->sun_path)];
        std::memset(buf, 0, sizeof(buf));
        buf[0] = 1;
        buf[1] = 0;
        if (path_len > 0)
        {
            std::memcpy(buf + 2, sun->sun_path, static_cast<size_t>(path_len));
        }
        return net_sock_create_socket_address(buf, 2 + path_len);
    }
    RET_OK(nullptr);
}

static bool net_sock_map_socket_option(int32_t level, int32_t name, int32_t* sys_level, int32_t* sys_name) noexcept
{
    if (level == -1 || level == 0xFFFF)
    {
        *sys_level = SOL_SOCKET;
        switch (name)
        {
        case 1:
#ifdef SO_DEBUG
            *sys_name = SO_DEBUG;
            return true;
#else
            return false;
#endif
        case 2:
#ifdef SO_ACCEPTCONN
            *sys_name = SO_ACCEPTCONN;
            return true;
#else
            return false;
#endif
        case 4:
            *sys_name = SO_REUSEADDR;
            return true;
        case 8:
            *sys_name = SO_KEEPALIVE;
            return true;
        case 0x10:
#ifdef SO_DONTROUTE
            *sys_name = SO_DONTROUTE;
            return true;
#else
            return false;
#endif
        case 0x20:
            *sys_name = SO_BROADCAST;
            return true;
        case 0x80:
            *sys_name = SO_LINGER;
            return true;
        case 0x100:
#ifdef SO_OOBINLINE
            *sys_name = SO_OOBINLINE;
            return true;
#else
            return false;
#endif
        case -129:
            *sys_name = SO_LINGER;
            return true;
        case -5:
            *sys_name = SO_REUSEADDR;
            return true;
        case 0x1001:
            *sys_name = SO_SNDBUF;
            return true;
        case 0x1002:
            *sys_name = SO_RCVBUF;
            return true;
        case 0x1003:
#ifdef SO_SNDLOWAT
            *sys_name = SO_SNDLOWAT;
            return true;
#else
            return false;
#endif
        case 0x1004:
#ifdef SO_RCVLOWAT
            *sys_name = SO_RCVLOWAT;
            return true;
#else
            return false;
#endif
        case 0x1005:
            *sys_name = SO_SNDTIMEO;
            return true;
        case 0x1006:
            *sys_name = SO_RCVTIMEO;
            return true;
        case 0x1007:
            *sys_name = SO_ERROR;
            return true;
        case 0x1008:
            *sys_name = SO_TYPE;
            return true;
        default:
            return false;
        }
    }
    if (level == 0)
    {
        *sys_level = IPPROTO_IP;
        switch (name)
        {
        case 1:
#ifdef IP_OPTIONS
            *sys_name = IP_OPTIONS;
            return true;
#else
            return false;
#endif
        case 2:
#ifdef IP_HDRINCL
            *sys_name = IP_HDRINCL;
            return true;
#else
            return false;
#endif
        case 3:
#ifdef IP_TOS
            *sys_name = IP_TOS;
            return true;
#else
            return false;
#endif
        case 4:
#ifdef IP_TTL
            *sys_name = IP_TTL;
            return true;
#else
            return false;
#endif
        case 9:
#ifdef IP_MULTICAST_IF
            *sys_name = IP_MULTICAST_IF;
            return true;
#else
            return false;
#endif
        case 10:
#ifdef IP_MULTICAST_TTL
            *sys_name = IP_MULTICAST_TTL;
            return true;
#else
            return false;
#endif
        case 11:
#ifdef IP_MULTICAST_LOOP
            *sys_name = IP_MULTICAST_LOOP;
            return true;
#else
            return false;
#endif
        case 12:
#ifdef IP_ADD_MEMBERSHIP
            *sys_name = IP_ADD_MEMBERSHIP;
            return true;
#else
            return false;
#endif
        case 13:
#ifdef IP_DROP_MEMBERSHIP
            *sys_name = IP_DROP_MEMBERSHIP;
            return true;
#else
            return false;
#endif
        case 14:
#ifdef IP_MTU_DISCOVER
            *sys_name = IP_MTU_DISCOVER;
            return true;
#else
            return false;
#endif
        default:
            return false;
        }
    }
    if (level == 6)
    {
        *sys_level = IPPROTO_TCP;
        switch (name)
        {
        case 1:
            *sys_name = TCP_NODELAY;
            return true;
        default:
            return false;
        }
    }
    if (level == 41)
    {
        *sys_level = IPPROTO_IPV6;
        switch (name)
        {
        case 27:
#ifdef IPV6_V6ONLY
            *sys_name = IPV6_V6ONLY;
            return true;
#else
            return false;
#endif
        default:
            return false;
        }
    }
    return false;
}

static bool net_sock_getsockopt_param(int fd, int32_t sys_level, int32_t sys_name, int32_t managed_name, int32_t* first, int32_t* second,
                             int32_t* out_error) noexcept
{
    *first = 0;
    *second = 0;
    if (managed_name == 0x80)
    {
        struct linger lg;
        socklen_t len = sizeof(lg);
        if (::getsockopt(fd, sys_level, sys_name, &lg, &len) < 0)
        {
            *out_error = net_sock_errno_to_wsa(errno);
            return false;
        }
        *first = lg.l_onoff != 0 ? 1 : 0;
        *second = lg.l_linger;
        return true;
    }
    if (managed_name == -129)
    {
        struct linger lg;
        socklen_t len = sizeof(lg);
        if (::getsockopt(fd, sys_level, sys_name, &lg, &len) < 0)
        {
            *out_error = net_sock_errno_to_wsa(errno);
            return false;
        }
        *first = lg.l_onoff != 0 ? 0 : 1;
        return true;
    }
    if (managed_name == 0x1005 || managed_name == 0x1006)
    {
        struct timeval tv;
        socklen_t len = sizeof(tv);
        if (::getsockopt(fd, sys_level, sys_name, &tv, &len) < 0)
        {
            *out_error = net_sock_errno_to_wsa(errno);
            return false;
        }
        int64_t ms = static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
        *first = static_cast<int32_t>(ms);
        return true;
    }
    int32_t val = 0;
    socklen_t len = sizeof(val);
    if (::getsockopt(fd, sys_level, sys_name, &val, &len) < 0)
    {
        *out_error = net_sock_errno_to_wsa(errno);
        return false;
    }
    if (sys_name == SO_ERROR && val != 0)
    {
        val = net_sock_errno_to_wsa(val);
    }
    *first = val;
    return true;
}

static bool net_sock_setsockopt_int(int fd, int32_t sys_level, int32_t sys_name, int32_t managed_name, int32_t value, int32_t* out_error) noexcept
{
    if (managed_name == -129)
    {
        struct linger lg;
        lg.l_onoff = value != 0 ? 0 : 1;
        lg.l_linger = 0;
        if (::setsockopt(fd, sys_level, sys_name, &lg, sizeof(lg)) < 0)
        {
            *out_error = net_sock_errno_to_wsa(errno);
            return false;
        }
        return true;
    }
    if (managed_name == 0x1005 || managed_name == 0x1006)
    {
        struct timeval tv;
        if (value < 0)
        {
            tv.tv_sec = 0;
            tv.tv_usec = 0;
        }
        else
        {
            tv.tv_sec = value / 1000;
            tv.tv_usec = (value % 1000) * 1000;
        }
        if (::setsockopt(fd, sys_level, sys_name, &tv, sizeof(tv)) < 0)
        {
            *out_error = net_sock_errno_to_wsa(errno);
            return false;
        }
        return true;
    }
    int32_t v = value;
    if (::setsockopt(fd, sys_level, sys_name, &v, sizeof(v)) < 0)
    {
        *out_error = net_sock_errno_to_wsa(errno);
        return false;
    }
    return true;
}

} // namespace

RtResultVoid SystemNetSocketsSocket::select_icall(vm::RtArray** sockets, int32_t micro_seconds, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (sockets == nullptr || *sockets == nullptr)
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_VOID_OK();
    }
    RET_ERR_ON_FAIL(net_sock_ensure_socket_fields());
    vm::RtArray* input = *sockets;
    int32_t input_count = vm::Array::get_array_length(input);
    std::vector<struct pollfd> pfds;
    std::vector<int32_t> modes;
    std::vector<int32_t> input_indices;
    int32_t mode = 0;
    for (int32_t i = 0; i < input_count; ++i)
    {
        vm::RtObject* obj = vm::Array::get_array_data_at<vm::RtObject*>(input, i);
        if (obj == nullptr)
        {
            ++mode;
            if (mode > 3)
            {
                net_sock_set_error(error, net_sock_kWsaEfault);
                RET_VOID_OK();
            }
            continue;
        }
        if (mode > 2)
        {
            net_sock_set_error(error, net_sock_kWsaEfault);
            RET_VOID_OK();
        }
        intptr_t fd = net_sock_get_socket_fd_from_object(obj);
        struct pollfd pfd;
        pfd.fd = (fd >= 0 && fd <= 0x7FFFFFFF) ? static_cast<int>(fd) : -1;
        pfd.events = (mode == 0) ? POLLIN : ((mode == 1) ? POLLOUT : POLLERR);
        pfd.revents = 0;
        pfds.push_back(pfd);
        modes.push_back(mode);
        input_indices.push_back(i);
    }
    const metadata::RtClass* ele_klass = vm::Array::get_array_element_class(input);
    if (pfds.empty())
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
            vm::RtArray*, empty_arr,
            LEANCLR_NEW_SZARRAY_FROM_ELE_KLASS_INTERNAL(ele_klass, 3, "icalls::SystemNetSocketsSocket::select_icall"));
        *sockets = empty_arr;
        RET_VOID_OK();
    }
    int32_t timeout_ms = (micro_seconds >= 0) ? (micro_seconds / 1000) : -1;
    int ret = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), timeout_ms);
    if (ret < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        *sockets = nullptr;
        RET_VOID_OK();
    }
    int32_t ready_count = 0;
    if (ret > 0)
    {
        for (size_t i = 0; i < pfds.size(); ++i)
        {
            short revents = pfds[i].revents;
            if (revents == 0)
            {
                continue;
            }
            if (modes[i] == 0)
            {
                if ((revents & (POLLIN | POLLERR)) != 0)
                {
                    ++ready_count;
                }
            }
            else if (modes[i] == 1)
            {
                if ((revents & (POLLOUT | POLLERR)) != 0)
                {
                    ++ready_count;
                }
            }
            else
            {
                if ((revents & POLLERR) != 0)
                {
                    ++ready_count;
                }
            }
        }
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtArray*, new_arr,
        LEANCLR_NEW_SZARRAY_FROM_ELE_KLASS_INTERNAL(ele_klass, ready_count + 3, "icalls::SystemNetSocketsSocket::select_icall"));
    if (ready_count > 0)
    {
        int32_t add_index = 0;
        for (size_t i = 0; i < pfds.size(); ++i)
        {
            short revents = pfds[i].revents;
            if (revents == 0)
            {
                continue;
            }
            bool is_ready = false;
            if (modes[i] == 0)
            {
                is_ready = (revents & (POLLIN | POLLERR)) != 0;
            }
            else if (modes[i] == 1)
            {
                is_ready = (revents & (POLLOUT | POLLERR)) != 0;
            }
            else
            {
                is_ready = (revents & POLLERR) != 0;
            }
            if (!is_ready)
            {
                continue;
            }
            vm::RtObject* obj = vm::Array::get_array_data_at<vm::RtObject*>(input, input_indices[i]);
            vm::Array::set_array_data_at<vm::RtObject*>(new_arr, add_index + modes[i], obj);
            ++add_index;
        }
    }
    *sockets = new_arr;
    RET_VOID_OK();
}
RtResult<bool> SystemNetSocketsSocket::poll_icall(intptr_t sock, int32_t mode, int32_t timeout, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(false);
    }
    short events = 0;
    if (mode == 0)
    {
        events = POLLIN;
    }
    else if (mode == 1)
    {
        events = POLLOUT;
    }
    else if (mode == 2)
    {
        events = POLLERR;
    }
    else
    {
        net_sock_set_error(error, net_sock_kWsaEfault);
        RET_OK(false);
    }
    struct pollfd pfd;
    pfd.fd = static_cast<int>(sock);
    pfd.events = events;
    pfd.revents = 0;
    int32_t timeout_ms = (timeout >= 0) ? (timeout / 1000) : -1;
    int ret = ::poll(&pfd, 1, timeout_ms);
    if (ret < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(false);
    }
    if (ret == 0)
    {
        RET_OK(false);
    }
    RET_OK(pfd.revents != 0);
}

RtResult<intptr_t> SystemNetSocketsSocket::accept_icall(intptr_t sock, int32_t* error, bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(-1);
    }
    int fd = -1;
    do
    {
        fd = ::accept(static_cast<int>(sock), nullptr, nullptr);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(-1);
    }
    RET_OK(static_cast<intptr_t>(fd));
}

RtResultVoid SystemNetSocketsSocket::bind_icall(intptr_t sock, vm::RtObject* sa, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    uint8_t buf[128];
    int32_t len = net_sock_read_socket_address(sa, buf, static_cast<int32_t>(sizeof(buf)));
    struct sockaddr_storage ss;
    socklen_t slen = 0;
    if (len < 0 || !net_sock_parse_socket_address(buf, len, &ss, &slen))
    {
        net_sock_set_error(error, net_sock_kWsaEafnosupport);
        RET_VOID_OK();
    }
    if (::bind(static_cast<int>(sock), reinterpret_cast<struct sockaddr*>(&ss), slen) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::listen_icall(intptr_t sock, int32_t backlog, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    if (backlog < 0)
    {
        backlog = 0;
    }
    if (::listen(static_cast<int>(sock), backlog) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::connect_icall(intptr_t sock, vm::RtObject* sa, int32_t* error, bool blocking) noexcept
{
    (void)blocking;
    SystemIOSelector::enable_pump();
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    uint8_t buf[128];
    int32_t len = net_sock_read_socket_address(sa, buf, static_cast<int32_t>(sizeof(buf)));
    struct sockaddr_storage ss;
    socklen_t slen = 0;
    if (len < 0 || !net_sock_parse_socket_address(buf, len, &ss, &slen))
    {
        net_sock_set_error(error, net_sock_kWsaEafnosupport);
        RET_VOID_OK();
    }
    if (::connect(static_cast<int>(sock), reinterpret_cast<struct sockaddr*>(&ss), slen) < 0)
    {
        int e = errno;
        net_sock_set_error(error, net_sock_errno_to_wsa(e));
    }
    else
    {
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::disconnect_icall(intptr_t sock, bool reuse, int32_t* error) noexcept
{
    (void)reuse;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    int fd = static_cast<int>(sock);
    int domain = AF_INET;
    int type = SOCK_STREAM;
    int proto = 0;
#ifdef SO_DOMAIN
    socklen_t dlen = sizeof(domain);
    if (::getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &domain, &dlen) < 0)
    {
        domain = AF_INET;
    }
#endif
    socklen_t tlen = sizeof(type);
    if (::getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &tlen) < 0)
    {
        type = SOCK_STREAM;
    }
#ifdef SO_PROTOCOL
    socklen_t plen = sizeof(proto);
    if (::getsockopt(fd, SOL_SOCKET, SO_PROTOCOL, &proto, &plen) < 0)
    {
        proto = 0;
    }
#endif
    int new_fd = ::socket(domain, type, proto);
    if (new_fd < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_VOID_OK();
    }
    if (::dup2(new_fd, fd) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        ::close(new_fd);
        RET_VOID_OK();
    }
    ::close(new_fd);
    RET_VOID_OK();
}

RtResult<int32_t> SystemNetSocketsSocket::receive_array_icall(intptr_t sock, void* bufarray, int32_t count, int32_t flags, int32_t* error,
                                                              bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    if (bufarray == nullptr || count <= 0)
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_OK(0);
    }
    std::vector<struct iovec> iov(static_cast<size_t>(count));
    const net_sock_ManagedWSABUF* bufs = reinterpret_cast<const net_sock_ManagedWSABUF*>(bufarray);
    for (int32_t i = 0; i < count; ++i)
    {
        iov[static_cast<size_t>(i)].iov_base = bufs[i].buf;
        iov[static_cast<size_t>(i)].iov_len = static_cast<size_t>(bufs[i].len > 0 ? bufs[i].len : 0);
    }
    struct msghdr msg;
    std::memset(&msg, 0, sizeof(msg));
    msg.msg_iov = iov.data();
    msg.msg_iovlen = iov.size();
    ssize_t n = ::recvmsg(static_cast<int>(sock), &msg, net_sock_native_flags(flags));
    if (n < 0)
    {
        int e = errno;
        net_sock_set_error(error, net_sock_errno_to_wsa(e));
        RET_OK(0);
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<int32_t> SystemNetSocketsSocket::receive_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, int32_t* error,
                                                        bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    ssize_t n = ::recv(static_cast<int>(sock), buffer, static_cast<size_t>(count), net_sock_native_flags(flags));
    if (n < 0)
    {
        int e = errno;
        net_sock_set_error(error, net_sock_errno_to_wsa(e));
        RET_OK(0);
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<int32_t> SystemNetSocketsSocket::receive_from_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags,
                                                             vm::RtObject** sockaddr, int32_t* error, bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    if (sockaddr == nullptr)
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_OK(0);
    }
    struct sockaddr_storage ss;
    std::memset(&ss, 0, sizeof(ss));
    socklen_t slen = sizeof(ss);
    ssize_t n = ::recvfrom(static_cast<int>(sock), buffer, static_cast<size_t>(count), net_sock_native_flags(flags),
                           reinterpret_cast<struct sockaddr*>(&ss), &slen);
    if (n < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(0);
    }
    if (slen > 0)
    {
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(vm::RtObject*, new_sa, net_sock_create_socket_address_from_native(reinterpret_cast<const struct sockaddr*>(&ss)));
        if (new_sa == nullptr)
        {
            net_sock_set_error(error, net_sock_kWsaEafnosupport);
        }
        *sockaddr = new_sa;
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<int32_t> SystemNetSocketsSocket::send_array_icall(intptr_t sock, void* bufarray, int32_t count, int32_t flags, int32_t* error,
                                                           bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    if (bufarray == nullptr || count <= 0)
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_OK(0);
    }
    std::vector<struct iovec> iov(static_cast<size_t>(count));
    const net_sock_ManagedWSABUF* bufs = reinterpret_cast<const net_sock_ManagedWSABUF*>(bufarray);
    for (int32_t i = 0; i < count; ++i)
    {
        iov[static_cast<size_t>(i)].iov_base = bufs[i].buf;
        iov[static_cast<size_t>(i)].iov_len = static_cast<size_t>(bufs[i].len > 0 ? bufs[i].len : 0);
    }
    struct msghdr msg;
    std::memset(&msg, 0, sizeof(msg));
    msg.msg_iov = iov.data();
    msg.msg_iovlen = iov.size();
    int32_t nflags = net_sock_native_flags(flags);
#ifdef MSG_NOSIGNAL
    nflags |= MSG_NOSIGNAL;
#endif
    ssize_t n = ::sendmsg(static_cast<int>(sock), &msg, nflags);
    if (n < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(0);
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<int32_t> SystemNetSocketsSocket::send_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, int32_t* error,
                                                     bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    int32_t nflags = net_sock_native_flags(flags);
#ifdef MSG_NOSIGNAL
    nflags |= MSG_NOSIGNAL;
#endif
    ssize_t n = ::send(static_cast<int>(sock), buffer, static_cast<size_t>(count), nflags);
    if (n < 0)
    {
        int e = errno;
        net_sock_set_error(error, net_sock_errno_to_wsa(e));
        RET_OK(0);
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<int32_t> SystemNetSocketsSocket::send_to_icall(intptr_t sock, uint8_t* buffer, int32_t count, int32_t flags, vm::RtObject* sa,
                                                        int32_t* error, bool blocking) noexcept
{
    (void)blocking;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(0);
    }
    uint8_t buf[128];
    int32_t len = net_sock_read_socket_address(sa, buf, static_cast<int32_t>(sizeof(buf)));
    struct sockaddr_storage ss;
    socklen_t slen = 0;
    if (len < 0 || !net_sock_parse_socket_address(buf, len, &ss, &slen))
    {
        net_sock_set_error(error, net_sock_kWsaEafnosupport);
        RET_OK(0);
    }
    int32_t nflags = net_sock_native_flags(flags);
#ifdef MSG_NOSIGNAL
    nflags |= MSG_NOSIGNAL;
#endif
    ssize_t n = ::sendto(static_cast<int>(sock), buffer, static_cast<size_t>(count), nflags,
                         reinterpret_cast<struct sockaddr*>(&ss), slen);
    if (n < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_OK(0);
    }
    RET_OK(static_cast<int32_t>(n));
}

RtResult<bool> SystemNetSocketsSocket::send_file_icall(intptr_t sock, vm::RtString* filename, vm::RtArray* pre_buffer, vm::RtArray* post_buffer,
                                                       int32_t flags, int32_t* error, bool blocking) noexcept
{
    (void)sock;
    (void)filename;
    (void)pre_buffer;
    (void)post_buffer;
    (void)flags;
    (void)blocking;
    net_sock_set_error(error, net_sock_kWsaEopnotsupp);
    RET_OK(false);
}

RtResult<bool> SystemNetSocketsSocket::duplicate_icall(intptr_t handle, int32_t target_process_id, intptr_t* duplicate_handle,
                                                       int32_t* error) noexcept
{
    (void)handle;
    (void)target_process_id;
    if (duplicate_handle != nullptr)
    {
        *duplicate_handle = 0;
    }
    net_sock_set_error(error, net_sock_kWsaEopnotsupp);
    RET_OK(false);
}

RtResultVoid SystemNetSocketsSocket::get_socket_option_arr_icall(intptr_t sock, int32_t level, int32_t name, vm::RtArray** byte_val,
                                                                 int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    if (byte_val == nullptr || *byte_val == nullptr)
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_VOID_OK();
    }
    int32_t sys_level = 0;
    int32_t sys_name = 0;
    if (!net_sock_map_socket_option(level, name, &sys_level, &sys_name))
    {
        net_sock_set_error(error, net_sock_kWsaEnoprotoopt);
        RET_VOID_OK();
    }
    vm::RtArray* arr = *byte_val;
    int32_t arr_len = vm::Array::get_array_length(arr);
    uint8_t* buffer = vm::Array::get_array_data_start_as<uint8_t>(arr);
    int fd = static_cast<int>(sock);
    if (name == 0x1005 || name == 0x1006)
    {
        struct timeval tv;
        socklen_t tv_len = sizeof(tv);
        if (::getsockopt(fd, sys_level, sys_name, &tv, &tv_len) < 0)
        {
            net_sock_set_error(error, net_sock_errno_to_wsa(errno));
            RET_VOID_OK();
        }
        int32_t ms = static_cast<int32_t>(static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000);
        if (arr_len >= static_cast<int32_t>(sizeof(ms)))
        {
            std::memcpy(buffer, &ms, sizeof(ms));
        }
        RET_VOID_OK();
    }
    socklen_t len = static_cast<socklen_t>(arr_len);
    if (::getsockopt(fd, sys_level, sys_name, buffer, &len) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        RET_VOID_OK();
    }
    if (sys_name == SO_ERROR && arr_len >= static_cast<int32_t>(sizeof(int32_t)))
    {
        int32_t val = 0;
        std::memcpy(&val, buffer, sizeof(val));
        if (val != 0)
        {
            val = net_sock_errno_to_wsa(val);
            std::memcpy(buffer, &val, sizeof(val));
        }
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::get_socket_option_obj_icall(intptr_t sock, int32_t level, int32_t name, vm::RtObject** obj_val,
                                                                 int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (obj_val == nullptr)
    {
        RET_VOID_OK();
    }
    *obj_val = nullptr;
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    int32_t sys_level = 0;
    int32_t sys_name = 0;
    if (!net_sock_map_socket_option(level, name, &sys_level, &sys_name))
    {
        net_sock_set_error(error, net_sock_kWsaEnoprotoopt);
        RET_VOID_OK();
    }
    int32_t first = 0;
    int32_t second = 0;
    int32_t opt_error = 0;
    if (!net_sock_getsockopt_param(static_cast<int>(sock), sys_level, sys_name, name, &first, &second, &opt_error))
    {
        net_sock_set_error(error, opt_error);
        RET_VOID_OK();
    }
    if (name == 0x80)
    {
        metadata::RtAssembly* assembly = vm::Assembly::find_by_name("System");
        if (assembly == nullptr)
        {
            DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(metadata::RtAssembly*, loaded, vm::Assembly::load_by_name("System"));
            assembly = loaded;
        }
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
            metadata::RtClass*, linger_class,
            assembly->mod->get_class_by_name2("System.Net.Sockets", "LingerOption", false, false));
        RET_ERR_ON_FAIL(vm::Class::initialize_all(linger_class));
        const metadata::RtFieldInfo* enabled_field = vm::Class::get_field_for_name(linger_class, "enabled", false);
        const metadata::RtFieldInfo* linger_field = vm::Class::get_field_for_name(linger_class, "lingerTime", false);
        if (enabled_field == nullptr || linger_field == nullptr)
        {
            RET_ERR(RtErr::BadImageFormat);
        }
        DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
            vm::RtObject*, linger_obj,
            LEANCLR_NEWOBJ_INTERNAL(linger_class, "icalls::SystemNetSocketsSocket::get_socket_option_obj_icall"));
        *reinterpret_cast<uint8_t*>(net_sock_instance_field_address(linger_obj, enabled_field)) = first != 0 ? 1 : 0;
        *reinterpret_cast<int32_t*>(net_sock_instance_field_address(linger_obj, linger_field)) = second;
        *obj_val = linger_obj;
        RET_VOID_OK();
    }
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(
        vm::RtObject*, boxed,
        LEANCLR_BOX_OBJECT_INTERNAL(vm::Class::get_corlib_types().cls_int32, &first,
                                    "icalls::SystemNetSocketsSocket::get_socket_option_obj_icall"));
    *obj_val = boxed;
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::set_socket_option_icall(intptr_t sock, int32_t level, int32_t name, vm::RtObject* obj_val,
                                                             vm::RtArray* byte_val, int32_t int_val, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    int32_t sys_level = 0;
    int32_t sys_name = 0;
    if (!net_sock_map_socket_option(level, name, &sys_level, &sys_name))
    {
        net_sock_set_error(error, net_sock_kWsaEnoprotoopt);
        RET_VOID_OK();
    }
    int fd = static_cast<int>(sock);
    if (byte_val != nullptr)
    {
        int32_t len = vm::Array::get_array_length(byte_val);
        const uint8_t* data = vm::Array::get_array_data_start_as<uint8_t>(byte_val);
        if (name == -129)
        {
            if (len != 1)
            {
                net_sock_set_error(error, net_sock_kWsaEinval);
                RET_VOID_OK();
            }
            struct linger lg;
            lg.l_linger = 0;
            lg.l_onoff = data[0] != 0 ? 0 : 1;
            if (::setsockopt(fd, sys_level, sys_name, &lg, sizeof(lg)) < 0)
            {
                net_sock_set_error(error, net_sock_errno_to_wsa(errno));
            }
            RET_VOID_OK();
        }
        if (::setsockopt(fd, sys_level, sys_name, data, static_cast<socklen_t>(len)) < 0)
        {
            net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        }
        RET_VOID_OK();
    }
    if (obj_val != nullptr)
    {
        if (name == 0x80)
        {
            const metadata::RtFieldInfo* enabled_field = vm::Class::get_field_for_name(obj_val->klass, "enabled", true);
            const metadata::RtFieldInfo* linger_field = vm::Class::get_field_for_name(obj_val->klass, "lingerTime", true);
            if (enabled_field == nullptr || linger_field == nullptr)
            {
                net_sock_set_error(error, net_sock_kWsaEinval);
                RET_VOID_OK();
            }
            bool enabled = *reinterpret_cast<uint8_t*>(net_sock_instance_field_address(obj_val, enabled_field)) != 0;
            int32_t seconds = *reinterpret_cast<int32_t*>(net_sock_instance_field_address(obj_val, linger_field));
            struct linger lg;
            lg.l_onoff = enabled ? 1 : 0;
            lg.l_linger = seconds;
            if (::setsockopt(fd, sys_level, sys_name, &lg, sizeof(lg)) < 0)
            {
                net_sock_set_error(error, net_sock_errno_to_wsa(errno));
            }
            RET_VOID_OK();
        }
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_VOID_OK();
    }
    if (!net_sock_setsockopt_int(fd, sys_level, sys_name, name, int_val, error))
    {
        RET_VOID_OK();
    }
    RET_VOID_OK();
}

RtResult<int32_t> SystemNetSocketsSocket::io_control_icall(intptr_t sock, int32_t ioctl_code, vm::RtArray* input, vm::RtArray* output,
                                                           int32_t* error) noexcept
{
    (void)output;
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_OK(-1);
    }
    int fd = static_cast<int>(sock);
    if (ioctl_code == 0x5421)
    {
        RET_OK(-1);
    }
    if (ioctl_code == 0x98000004)
    {
        if (input == nullptr || vm::Array::get_array_length(input) < 12)
        {
            net_sock_set_error(error, net_sock_kWsaEinval);
            RET_OK(-1);
        }
        const uint8_t* data = vm::Array::get_array_data_start_as<uint8_t>(input);
        uint32_t onoff = 0;
        uint32_t keep_time = 0;
        uint32_t keep_interval = 0;
        std::memcpy(&onoff, data, 4);
        std::memcpy(&keep_time, data + 4, 4);
        std::memcpy(&keep_interval, data + 8, 4);
        int32_t enable = onoff != 0 ? 1 : 0;
        if (::setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &enable, sizeof(enable)) < 0)
        {
            net_sock_set_error(error, net_sock_errno_to_wsa(errno));
            RET_OK(-1);
        }
#ifdef TCP_KEEPIDLE
        if (onoff != 0)
        {
            int32_t idle = static_cast<int32_t>(keep_time / 1000);
            if (idle <= 0)
            {
                idle = 1;
            }
            int32_t intvl = static_cast<int32_t>(keep_interval / 1000);
            if (intvl <= 0)
            {
                intvl = 1;
            }
            if (::setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle)) < 0)
            {
                net_sock_set_error(error, net_sock_errno_to_wsa(errno));
                RET_OK(-1);
            }
            if (::setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl)) < 0)
            {
                net_sock_set_error(error, net_sock_errno_to_wsa(errno));
                RET_OK(-1);
            }
        }
#endif
        RET_OK(0);
    }
    net_sock_set_error(error, net_sock_kWsaEopnotsupp);
    RET_OK(-1);
}

RtResultVoid SystemNetSocketsSocket::close_icall(intptr_t sock, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        RET_VOID_OK();
    }
    if (::close(static_cast<int>(sock)) < 0)
    {
        if (errno != EBADF)
        {
            net_sock_set_error(error, net_sock_errno_to_wsa(errno));
        }
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::shutdown_icall(intptr_t sock, int32_t how, int32_t* error) noexcept
{
    net_sock_set_error(error, net_sock_kErrSuccess);
    if (!net_sock_valid_socket(sock))
    {
        net_sock_set_error(error, net_sock_kWsaEnotsock);
        RET_VOID_OK();
    }
    int nhow = 0;
    if (how == 0)
    {
        nhow = SHUT_RD;
    }
    else if (how == 1)
    {
        nhow = SHUT_WR;
    }
    else if (how == 2)
    {
        nhow = SHUT_RDWR;
    }
    else
    {
        net_sock_set_error(error, net_sock_kWsaEinval);
        RET_VOID_OK();
    }
    if (::shutdown(static_cast<int>(sock), nhow) < 0)
    {
        net_sock_set_error(error, net_sock_errno_to_wsa(errno));
    }
    RET_VOID_OK();
}

RtResultVoid SystemNetSocketsSocket::cancel_blocking_socket_operation(vm::RtObject* thread) noexcept
{
    (void)thread;
    RET_VOID_OK();
}

RtResult<bool> SystemNetSocketsSocket::supports_port_reuse(int32_t protocol) noexcept
{
    (void)protocol;
    RET_OK(false);
}

RtResult<bool> SystemNetSocketsSocket::is_protocol_supported_internal(int32_t network_interface_component) noexcept
{
    RET_OK(network_interface_component == 0 || network_interface_component == 1);
}

RtResult<int32_t> SystemNetSocketsSocketException::wsa_get_last_error_icall() noexcept
{
    RET_OK(net_sock_s_last_wsa_error);
}

static RtResultVoid net_sock_socket_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    int32_t p0 = EvalStackOp::get_param<int32_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t* p3 = EvalStackOp::get_param<int32_t*>(params, 3);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(intptr_t, result, SystemNetSocketsSocket::socket_icall(p0, p1, p2, p3));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_available_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t* p1 = EvalStackOp::get_param<int32_t*>(params, 1);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::available_icall(p0, p1));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_local_end_point_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(vm::RtObject*, result, SystemNetSocketsSocket::local_end_point_icall(p0, p1, p2));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_remote_end_point_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(vm::RtObject*, result, SystemNetSocketsSocket::remote_end_point_icall(p0, p1, p2));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_blocking_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    bool p1 = EvalStackOp::get_param<bool>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::blocking_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_select_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    vm::RtArray** p0 = EvalStackOp::get_param<vm::RtArray**>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::select_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_poll_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t* p3 = EvalStackOp::get_param<int32_t*>(params, 3);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetSocketsSocket::poll_icall(p0, p1, p2, p3));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_sock_accept_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t* p1 = EvalStackOp::get_param<int32_t*>(params, 1);
    bool p2 = EvalStackOp::get_param<bool>(params, 2);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(intptr_t, result, SystemNetSocketsSocket::accept_icall(p0, p1, p2));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_bind_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    vm::RtObject* p1 = EvalStackOp::get_param<vm::RtObject*>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::bind_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_listen_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::listen_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_connect_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    vm::RtObject* p1 = EvalStackOp::get_param<vm::RtObject*>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    bool p3 = EvalStackOp::get_param<bool>(params, 3);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::connect_icall(p0, p1, p2, p3));
    RET_VOID_OK();
}

static RtResultVoid net_sock_disconnect_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    bool p1 = EvalStackOp::get_param<bool>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::disconnect_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_receive_array_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    void* p1 = EvalStackOp::get_param<void*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    bool p5 = EvalStackOp::get_param<bool>(params, 5);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::receive_array_icall(p0, p1, p2, p3, p4, p5));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_receive_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    uint8_t* p1 = EvalStackOp::get_param<uint8_t*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    bool p5 = EvalStackOp::get_param<bool>(params, 5);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::receive_icall(p0, p1, p2, p3, p4, p5));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_receive_from_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    uint8_t* p1 = EvalStackOp::get_param<uint8_t*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    vm::RtObject** p4 = EvalStackOp::get_param<vm::RtObject**>(params, 4);
    int32_t* p5 = EvalStackOp::get_param<int32_t*>(params, 5);
    bool p6 = EvalStackOp::get_param<bool>(params, 6);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::receive_from_icall(p0, p1, p2, p3, p4, p5, p6));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_send_array_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    void* p1 = EvalStackOp::get_param<void*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    bool p5 = EvalStackOp::get_param<bool>(params, 5);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::send_array_icall(p0, p1, p2, p3, p4, p5));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_send_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    uint8_t* p1 = EvalStackOp::get_param<uint8_t*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    bool p5 = EvalStackOp::get_param<bool>(params, 5);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::send_icall(p0, p1, p2, p3, p4, p5));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_send_to_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    uint8_t* p1 = EvalStackOp::get_param<uint8_t*>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    int32_t p3 = EvalStackOp::get_param<int32_t>(params, 3);
    vm::RtObject* p4 = EvalStackOp::get_param<vm::RtObject*>(params, 4);
    int32_t* p5 = EvalStackOp::get_param<int32_t*>(params, 5);
    bool p6 = EvalStackOp::get_param<bool>(params, 6);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::send_to_icall(p0, p1, p2, p3, p4, p5, p6));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_send_file_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    vm::RtString* p1 = EvalStackOp::get_param<vm::RtString*>(params, 1);
    vm::RtArray* p2 = EvalStackOp::get_param<vm::RtArray*>(params, 2);
    vm::RtArray* p3 = EvalStackOp::get_param<vm::RtArray*>(params, 3);
    int32_t p4 = EvalStackOp::get_param<int32_t>(params, 4);
    int32_t* p5 = EvalStackOp::get_param<int32_t*>(params, 5);
    bool p6 = EvalStackOp::get_param<bool>(params, 6);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetSocketsSocket::send_file_icall(p0, p1, p2, p3, p4, p5, p6));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_sock_duplicate_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    intptr_t* p2 = EvalStackOp::get_param<intptr_t*>(params, 2);
    int32_t* p3 = EvalStackOp::get_param<int32_t*>(params, 3);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetSocketsSocket::duplicate_icall(p0, p1, p2, p3));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_sock_get_socket_option_arr_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    vm::RtArray** p3 = EvalStackOp::get_param<vm::RtArray**>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::get_socket_option_arr_icall(p0, p1, p2, p3, p4));
    RET_VOID_OK();
}

static RtResultVoid net_sock_get_socket_option_obj_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    vm::RtObject** p3 = EvalStackOp::get_param<vm::RtObject**>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::get_socket_option_obj_icall(p0, p1, p2, p3, p4));
    RET_VOID_OK();
}

static RtResultVoid net_sock_set_socket_option_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t p2 = EvalStackOp::get_param<int32_t>(params, 2);
    vm::RtObject* p3 = EvalStackOp::get_param<vm::RtObject*>(params, 3);
    vm::RtArray* p4 = EvalStackOp::get_param<vm::RtArray*>(params, 4);
    int32_t p5 = EvalStackOp::get_param<int32_t>(params, 5);
    int32_t* p6 = EvalStackOp::get_param<int32_t*>(params, 6);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::set_socket_option_icall(p0, p1, p2, p3, p4, p5, p6));
    RET_VOID_OK();
}

static RtResultVoid net_sock_io_control_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    vm::RtArray* p2 = EvalStackOp::get_param<vm::RtArray*>(params, 2);
    vm::RtArray* p3 = EvalStackOp::get_param<vm::RtArray*>(params, 3);
    int32_t* p4 = EvalStackOp::get_param<int32_t*>(params, 4);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocket::io_control_icall(p0, p1, p2, p3, p4));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static RtResultVoid net_sock_close_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t* p1 = EvalStackOp::get_param<int32_t*>(params, 1);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::close_icall(p0, p1));
    RET_VOID_OK();
}

static RtResultVoid net_sock_shutdown_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    intptr_t p0 = EvalStackOp::get_param<intptr_t>(params, 0);
    int32_t p1 = EvalStackOp::get_param<int32_t>(params, 1);
    int32_t* p2 = EvalStackOp::get_param<int32_t*>(params, 2);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::shutdown_icall(p0, p1, p2));
    RET_VOID_OK();
}

static RtResultVoid net_sock_cancel_blocking_socket_operation_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    vm::RtObject* p0 = EvalStackOp::get_param<vm::RtObject*>(params, 0);
    RET_ERR_ON_FAIL(SystemNetSocketsSocket::cancel_blocking_socket_operation(p0));
    RET_VOID_OK();
}

static RtResultVoid net_sock_supports_port_reuse_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    int32_t p0 = EvalStackOp::get_param<int32_t>(params, 0);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetSocketsSocket::supports_port_reuse(p0));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_sock_is_protocol_supported_internal_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    int32_t p0 = EvalStackOp::get_param<int32_t>(params, 0);
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, SystemNetSocketsSocket::is_protocol_supported_internal(p0));
    EvalStackOp::set_return(ret, static_cast<int32_t>(result));
    RET_VOID_OK();
}

static RtResultVoid net_sock_wsa_get_last_error_icall_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params, interp::RtStackObject* ret) noexcept
{
    (void)ret;
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(int32_t, result, SystemNetSocketsSocketException::wsa_get_last_error_icall());
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

static vm::InternalCallEntry s_internal_call_entries_system_net_sockets_socket[] = {
    {"System.Net.Sockets.Socket::Socket_icall(System.Net.Sockets.AddressFamily,System.Net.Sockets.SocketType,System.Net.Sockets.ProtocolType,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::socket_icall, net_sock_socket_icall_invoker},
    {"System.Net.Sockets.Socket::Available_icall(System.IntPtr,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::available_icall, net_sock_available_icall_invoker},
    {"System.Net.Sockets.Socket::LocalEndPoint_icall(System.IntPtr,System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::local_end_point_icall, net_sock_local_end_point_icall_invoker},
    {"System.Net.Sockets.Socket::RemoteEndPoint_icall(System.IntPtr,System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::remote_end_point_icall, net_sock_remote_end_point_icall_invoker},
    {"System.Net.Sockets.Socket::Blocking_icall(System.IntPtr,System.Boolean,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::blocking_icall, net_sock_blocking_icall_invoker},
    {"System.Net.Sockets.Socket::Select_icall(System.Net.Sockets.Socket[]&,System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::select_icall, net_sock_select_icall_invoker},
    {"System.Net.Sockets.Socket::Poll_icall(System.IntPtr,System.Net.Sockets.SelectMode,System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::poll_icall, net_sock_poll_icall_invoker},
    {"System.Net.Sockets.Socket::Accept_icall(System.IntPtr,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::accept_icall, net_sock_accept_icall_invoker},
    {"System.Net.Sockets.Socket::Bind_icall(System.IntPtr,System.Net.SocketAddress,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::bind_icall, net_sock_bind_icall_invoker},
    {"System.Net.Sockets.Socket::Listen_icall(System.IntPtr,System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::listen_icall, net_sock_listen_icall_invoker},
    {"System.Net.Sockets.Socket::Connect_icall(System.IntPtr,System.Net.SocketAddress,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::connect_icall, net_sock_connect_icall_invoker},
    {"System.Net.Sockets.Socket::Disconnect_icall(System.IntPtr,System.Boolean,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::disconnect_icall, net_sock_disconnect_icall_invoker},
    {"System.Net.Sockets.Socket::Receive_array_icall(System.IntPtr,System.Net.Sockets.Socket/WSABUF*,System.Int32,System.Net.Sockets.SocketFlags,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::receive_array_icall, net_sock_receive_array_icall_invoker},
    {"System.Net.Sockets.Socket::Receive_icall(System.IntPtr,System.Byte*,System.Int32,System.Net.Sockets.SocketFlags,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::receive_icall, net_sock_receive_icall_invoker},
    {"System.Net.Sockets.Socket::ReceiveFrom_icall(System.IntPtr,System.Byte*,System.Int32,System.Net.Sockets.SocketFlags,System.Net.SocketAddress&,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::receive_from_icall, net_sock_receive_from_icall_invoker},
    {"System.Net.Sockets.Socket::Send_array_icall(System.IntPtr,System.Net.Sockets.Socket/WSABUF*,System.Int32,System.Net.Sockets.SocketFlags,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::send_array_icall, net_sock_send_array_icall_invoker},
    {"System.Net.Sockets.Socket::Send_icall(System.IntPtr,System.Byte*,System.Int32,System.Net.Sockets.SocketFlags,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::send_icall, net_sock_send_icall_invoker},
    {"System.Net.Sockets.Socket::SendTo_icall(System.IntPtr,System.Byte*,System.Int32,System.Net.Sockets.SocketFlags,System.Net.SocketAddress,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::send_to_icall, net_sock_send_to_icall_invoker},
    {"System.Net.Sockets.Socket::SendFile_icall(System.IntPtr,System.String,System.Byte[],System.Byte[],System.Net.Sockets.TransmitFileOptions,System.Int32&,System.Boolean)", (vm::InternalCallFunction)&SystemNetSocketsSocket::send_file_icall, net_sock_send_file_icall_invoker},
    {"System.Net.Sockets.Socket::Duplicate_icall(System.IntPtr,System.Int32,System.IntPtr&,System.IO.MonoIOError&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::duplicate_icall, net_sock_duplicate_icall_invoker},
    {"System.Net.Sockets.Socket::GetSocketOption_arr_icall(System.IntPtr,System.Net.Sockets.SocketOptionLevel,System.Net.Sockets.SocketOptionName,System.Byte[]&,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::get_socket_option_arr_icall, net_sock_get_socket_option_arr_icall_invoker},
    {"System.Net.Sockets.Socket::GetSocketOption_obj_icall(System.IntPtr,System.Net.Sockets.SocketOptionLevel,System.Net.Sockets.SocketOptionName,System.Object&,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::get_socket_option_obj_icall, net_sock_get_socket_option_obj_icall_invoker},
    {"System.Net.Sockets.Socket::SetSocketOption_icall(System.IntPtr,System.Net.Sockets.SocketOptionLevel,System.Net.Sockets.SocketOptionName,System.Object,System.Byte[],System.Int32,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::set_socket_option_icall, net_sock_set_socket_option_icall_invoker},
    {"System.Net.Sockets.Socket::IOControl_icall(System.IntPtr,System.Int32,System.Byte[],System.Byte[],System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::io_control_icall, net_sock_io_control_icall_invoker},
    {"System.Net.Sockets.Socket::Close_icall(System.IntPtr,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::close_icall, net_sock_close_icall_invoker},
    {"System.Net.Sockets.Socket::Shutdown_icall(System.IntPtr,System.Net.Sockets.SocketShutdown,System.Int32&)", (vm::InternalCallFunction)&SystemNetSocketsSocket::shutdown_icall, net_sock_shutdown_icall_invoker},
    {"System.Net.Sockets.Socket::cancel_blocking_socket_operation(System.Threading.Thread)", (vm::InternalCallFunction)&SystemNetSocketsSocket::cancel_blocking_socket_operation, net_sock_cancel_blocking_socket_operation_invoker},
    {"System.Net.Sockets.Socket::SupportsPortReuse(System.Net.Sockets.ProtocolType)", (vm::InternalCallFunction)&SystemNetSocketsSocket::supports_port_reuse, net_sock_supports_port_reuse_invoker},
    {"System.Net.Sockets.Socket::IsProtocolSupported_internal(System.Net.NetworkInformation.NetworkInterfaceComponent)", (vm::InternalCallFunction)&SystemNetSocketsSocket::is_protocol_supported_internal, net_sock_is_protocol_supported_internal_invoker},
};

static vm::InternalCallEntry s_internal_call_entries_system_net_sockets_socket_exception[] = {
    {"System.Net.Sockets.SocketException::WSAGetLastError_icall()", (vm::InternalCallFunction)&SystemNetSocketsSocketException::wsa_get_last_error_icall, net_sock_wsa_get_last_error_icall_invoker},
};

utils::Span<vm::InternalCallEntry> SystemNetSocketsSocket::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_system_net_sockets_socket,
                                              sizeof(s_internal_call_entries_system_net_sockets_socket) / sizeof(vm::InternalCallEntry));
}

utils::Span<vm::InternalCallEntry> SystemNetSocketsSocketException::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_system_net_sockets_socket_exception,
                                              sizeof(s_internal_call_entries_system_net_sockets_socket_exception) / sizeof(vm::InternalCallEntry));
}

#else

RtResult<intptr_t> SystemNetSocketsSocket::socket_icall(int32_t p0, int32_t p1, int32_t p2, int32_t* p3) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::available_icall(intptr_t p0, int32_t* p1) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<vm::RtObject*> SystemNetSocketsSocket::local_end_point_icall(intptr_t p0, int32_t p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<vm::RtObject*> SystemNetSocketsSocket::remote_end_point_icall(intptr_t p0, int32_t p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::blocking_icall(intptr_t p0, bool p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::select_icall(vm::RtArray** p0, int32_t p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetSocketsSocket::poll_icall(intptr_t p0, int32_t p1, int32_t p2, int32_t* p3) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<intptr_t> SystemNetSocketsSocket::accept_icall(intptr_t p0, int32_t* p1, bool p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::bind_icall(intptr_t p0, vm::RtObject* p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::listen_icall(intptr_t p0, int32_t p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::connect_icall(intptr_t p0, vm::RtObject* p1, int32_t* p2, bool p3) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::disconnect_icall(intptr_t p0, bool p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::receive_array_icall(intptr_t p0, void* p1, int32_t p2, int32_t p3, int32_t* p4, bool p5) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::receive_icall(intptr_t p0, uint8_t* p1, int32_t p2, int32_t p3, int32_t* p4, bool p5) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::receive_from_icall(intptr_t p0, uint8_t* p1, int32_t p2, int32_t p3, vm::RtObject** p4, int32_t* p5, bool p6) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::send_array_icall(intptr_t p0, void* p1, int32_t p2, int32_t p3, int32_t* p4, bool p5) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::send_icall(intptr_t p0, uint8_t* p1, int32_t p2, int32_t p3, int32_t* p4, bool p5) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::send_to_icall(intptr_t p0, uint8_t* p1, int32_t p2, int32_t p3, vm::RtObject* p4, int32_t* p5, bool p6) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetSocketsSocket::send_file_icall(intptr_t p0, vm::RtString* p1, vm::RtArray* p2, vm::RtArray* p3, int32_t p4, int32_t* p5, bool p6) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetSocketsSocket::duplicate_icall(intptr_t p0, int32_t p1, intptr_t* p2, int32_t* p3) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::get_socket_option_arr_icall(intptr_t p0, int32_t p1, int32_t p2, vm::RtArray** p3, int32_t* p4) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::get_socket_option_obj_icall(intptr_t p0, int32_t p1, int32_t p2, vm::RtObject** p3, int32_t* p4) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::set_socket_option_icall(intptr_t p0, int32_t p1, int32_t p2, vm::RtObject* p3, vm::RtArray* p4, int32_t p5, int32_t* p6) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocket::io_control_icall(intptr_t p0, int32_t p1, vm::RtArray* p2, vm::RtArray* p3, int32_t* p4) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::close_icall(intptr_t p0, int32_t* p1) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::shutdown_icall(intptr_t p0, int32_t p1, int32_t* p2) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResultVoid SystemNetSocketsSocket::cancel_blocking_socket_operation(vm::RtObject* p0) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetSocketsSocket::supports_port_reuse(int32_t p0) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<bool> SystemNetSocketsSocket::is_protocol_supported_internal(int32_t p0) noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

RtResult<int32_t> SystemNetSocketsSocketException::wsa_get_last_error_icall() noexcept
{
    RET_ERR(RtErr::NotImplemented);
}

utils::Span<vm::InternalCallEntry> SystemNetSocketsSocket::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>();
}

utils::Span<vm::InternalCallEntry> SystemNetSocketsSocketException::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>();
}
#endif

} // namespace icalls
} // namespace leanclr
