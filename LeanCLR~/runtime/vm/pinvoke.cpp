#include "pinvoke.h"

#include <cstdio>
#include <cstring>

#if LEANCLR_PLATFORM_POSIX
#include <dlfcn.h>
#endif

#include "method.h"
#include "class.h"
#include "metadata/module_def.h"
#include "utils/string_builder.h"
#include "utils/string_util.h"
#include "metadata/metadata_name.h"

namespace leanclr
{
namespace vm
{

// Static maps for internal call functions
static utils::HashMap<const char*, PInvokeRegistry, utils::CStrHasher, utils::CStrCompare> g_internalcall_map;
static utils::HashMap<const char*, void*, utils::CStrHasher, utils::CStrCompare> g_pinvoke_library_map;

// Register an internal call function by name
void PInvokes::register_pinvoke(const char* name, PInvokeFunction func, PInvokeInvoker invoker)
{
    assert(g_internalcall_map.find(name) == g_internalcall_map.end() && "PInvoke already registered");
    g_internalcall_map[name] = PInvokeRegistry{func, invoker};
}

// Get internal call by name
const PInvokeRegistry* PInvokes::get_pinvoke(const char* name)
{
    auto it = g_internalcall_map.find(name);
    if (it != g_internalcall_map.end())
        return &it->second;
    return nullptr;
}

PInvokeFunction PInvokes::get_pinvoke_function(const char* dll_name_no_ext, const char* function_name)
{
    if (dll_name_no_ext == nullptr || function_name == nullptr)
    {
        return nullptr;
    }
#if LEANCLR_PLATFORM_POSIX
    if (std::strcmp(dll_name_no_ext, "__Internal") == 0)
    {
        return reinterpret_cast<PInvokeFunction>(dlsym(RTLD_DEFAULT, function_name));
    }
    void* handle = nullptr;
    auto it = g_pinvoke_library_map.find(dll_name_no_ext);
    if (it != g_pinvoke_library_map.end())
    {
        handle = it->second;
    }
    else
    {
        char lib_file_name[512];
        if (std::strstr(dll_name_no_ext, ".so") != nullptr)
        {
            std::snprintf(lib_file_name, sizeof(lib_file_name), "%s", dll_name_no_ext);
        }
        else
        {
            std::snprintf(lib_file_name, sizeof(lib_file_name), "lib%s.so", dll_name_no_ext);
        }
        handle = dlopen(lib_file_name, RTLD_LAZY | RTLD_LOCAL);
        if (handle == nullptr && std::strstr(dll_name_no_ext, ".so") == nullptr)
        {
            std::snprintf(lib_file_name, sizeof(lib_file_name), "%s.so", dll_name_no_ext);
            handle = dlopen(lib_file_name, RTLD_LAZY | RTLD_LOCAL);
        }
        g_pinvoke_library_map[dll_name_no_ext] = handle;
    }
    if (handle == nullptr)
    {
        return nullptr;
    }
    return reinterpret_cast<PInvokeFunction>(dlsym(handle, function_name));
#else
    return nullptr;
#endif
}

// Get internal call by method info (builds full method name with params)
RtResult<const PInvokeRegistry*> PInvokes::get_pinvoke_by_method(const metadata::RtMethodInfo* method)
{
    // Try with full method name (including parameters)
    utils::Utf8StringBuilder sb;
    {
        // signature: [ModuleName]Namespace.Class.Method(params)
        sb.append_char('[');
        sb.append_cstr(method->parent->image->get_name_no_ext());
        sb.append_char(']');
        size_t length = sb.length();
        RET_ERR_ON_FAIL(metadata::MetadataName::append_method_full_name_with_params(sb, method, metadata::TypeNameFormat::InternalName));
        const char* signature_with_module = sb.get_const_chars();
        auto it = g_internalcall_map.find(signature_with_module);
        if (it != g_internalcall_map.end())
            RET_OK(&it->second);

        // signature: Namespace.Class.Method(params)
        const char* signature_without_module = sb.get_const_chars() + length;
        it = g_internalcall_map.find(signature_without_module);
        if (it != g_internalcall_map.end())
            RET_OK(&it->second);
    }

    // Try with method name without parameters
    {
        // signature: Namespace.Class.Method
        sb.clear();
        sb.append_char('[');
        sb.append_cstr(method->parent->image->get_name_no_ext());
        sb.append_char(']');
        size_t length = sb.length();
        RET_ERR_ON_FAIL(metadata::MetadataName::append_method_full_name_without_params(sb, method, metadata::TypeNameFormat::InternalName));

        const char* signature_with_module = sb.get_const_chars();
        auto it = g_internalcall_map.find(signature_with_module);
        if (it != g_internalcall_map.end())
            RET_OK(&it->second);
        const char* signature_without_module = sb.get_const_chars() + length;
        it = g_internalcall_map.find(signature_without_module);
        if (it != g_internalcall_map.end())
            RET_OK(&it->second);
    }

    RET_OK(nullptr);
}

// Initialize internal calls system
void PInvokes::initialize()
{
}

} // namespace vm
} // namespace leanclr
