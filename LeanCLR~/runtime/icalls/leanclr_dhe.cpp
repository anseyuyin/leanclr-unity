#include "leanclr_dhe.h"

#include "metadata/dhe.h"
#include "utils/string_builder.h"
#include "vm/rt_string.h"

namespace leanclr
{
namespace icalls
{

RtResultVoid LeanCLRDhe::load_runtime_diff_text(vm::RtString* text) noexcept
{
    if (text == nullptr)
    {
        RET_ERR(RtErr::ArgumentNull);
    }
    utils::Utf8StringBuilder text_utf8(vm::String::get_chars_ptr(text), static_cast<size_t>(vm::String::get_length(text)));
    return metadata::Dhe::load_runtime_diff_text(text_utf8.get_const_chars(), text_utf8.length());
}

RtResult<bool> LeanCLRDhe::is_hot_module(vm::RtString* module_name) noexcept
{
    if (module_name == nullptr)
    {
        RET_ERR(RtErr::ArgumentNull);
    }
    utils::Utf8StringBuilder name_utf8(vm::String::get_chars_ptr(module_name), static_cast<size_t>(vm::String::get_length(module_name)));
    RET_OK(metadata::Dhe::is_hot_module_by_name(name_utf8.get_const_chars()));
}

RtResult<vm::RtString*> LeanCLRDhe::get_stats() noexcept
{
    std::string text = metadata::Dhe::get_stats_text();
    RET_OK(vm::String::create_string_from_utf8cstr(text.c_str()));
}

RtResult<vm::RtString*> LeanCLRDhe::get_trace() noexcept
{
    std::string text = metadata::Dhe::get_trace_text();
    RET_OK(vm::String::create_string_from_utf8cstr(text.c_str()));
}

RtResultVoid LeanCLRDhe::reset_stats() noexcept
{
    metadata::Dhe::reset_stats();
    RET_VOID_OK();
}

/// @icall: LeanCLR.Dhe::LoadRuntimeDiffText
static RtResultVoid load_runtime_diff_text_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                                   interp::RtStackObject*) noexcept
{
    vm::RtString* text = EvalStackOp::get_param<vm::RtString*>(params, 0);
    return LeanCLRDhe::load_runtime_diff_text(text);
}

/// @icall: LeanCLR.Dhe::IsHotModule
static RtResultVoid is_hot_module_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject* params,
                                          interp::RtStackObject* ret) noexcept
{
    vm::RtString* module_name = EvalStackOp::get_param<vm::RtString*>(params, 0);
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(bool, result, LeanCLRDhe::is_hot_module(module_name));
    EvalStackOp::set_return(ret, result);
    RET_VOID_OK();
}

/// @icall: LeanCLR.Dhe::GetStats
static RtResultVoid get_stats_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject*,
                                      interp::RtStackObject* ret) noexcept
{
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(vm::RtString*, text, LeanCLRDhe::get_stats());
    EvalStackOp::set_return(ret, text);
    RET_VOID_OK();
}

/// @icall: LeanCLR.Dhe::GetTrace
static RtResultVoid get_trace_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject*,
                                      interp::RtStackObject* ret) noexcept
{
    DECLARING_AND_UNWRAP_OR_RET_ERR_ON_FAIL(vm::RtString*, text, LeanCLRDhe::get_trace());
    EvalStackOp::set_return(ret, text);
    RET_VOID_OK();
}

/// @icall: LeanCLR.Dhe::ResetStats
static RtResultVoid reset_stats_invoker(metadata::RtManagedMethodPointer, const metadata::RtMethodInfo*, const interp::RtStackObject*,
                                        interp::RtStackObject*) noexcept
{
    return LeanCLRDhe::reset_stats();
}

static vm::InternalCallEntry s_internal_call_entries_leanclr_dhe[] = {
    {"LeanCLR.Dhe::LoadRuntimeDiffText", (vm::InternalCallFunction)&LeanCLRDhe::load_runtime_diff_text, load_runtime_diff_text_invoker},
    {"LeanCLR.Dhe::IsHotModule", (vm::InternalCallFunction)&LeanCLRDhe::is_hot_module, is_hot_module_invoker},
    {"LeanCLR.Dhe::GetStats", (vm::InternalCallFunction)&LeanCLRDhe::get_stats, get_stats_invoker},
    {"LeanCLR.Dhe::GetTrace", (vm::InternalCallFunction)&LeanCLRDhe::get_trace, get_trace_invoker},
    {"LeanCLR.Dhe::ResetStats", (vm::InternalCallFunction)&LeanCLRDhe::reset_stats, reset_stats_invoker},
};

utils::Span<vm::InternalCallEntry> LeanCLRDhe::get_internal_call_entries() noexcept
{
    return utils::Span<vm::InternalCallEntry>(s_internal_call_entries_leanclr_dhe,
                                              sizeof(s_internal_call_entries_leanclr_dhe) / sizeof(vm::InternalCallEntry));
}

} // namespace icalls
} // namespace leanclr
