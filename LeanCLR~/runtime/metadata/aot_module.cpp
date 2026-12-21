#include "aot_module.h"
#include "codegen/aot_generic.h"
#include "metadata_compare.h"
#include "dhe.h"
#include "utils/hashmap.h"
#include "utils/string_util.h"

namespace leanclr
{
namespace metadata
{

utils::HashMap<const char*, const RtAotModuleData*, utils::CStrHasher, utils::CStrCompare> s_aotModuleMap;

void AotModule::register_aot_modules(const RtAotModulesData* initData)
{
    for (uint32_t i = 0; i < initData->module_count; i++)
    {
        const RtAotModuleData* moduleData = initData->modules[i];
        s_aotModuleMap.insert({moduleData->module_name, moduleData});
    }
}

const RtAotModuleData* AotModule::find_aot_module_by_name(const char* module_name)
{
    auto it = s_aotModuleMap.find(module_name);
    return it != s_aotModuleMap.end() ? it->second : nullptr;
}

const RtAotMethodDefData* AotModule::find_aot_method_impl(const RtMethodInfo* method)
{
    const RtModuleDef* module = method->parent->image;
    uint32_t lookup_token = method->token;
    if (Dhe::is_hot_module(module))
    {
        // Generic method instances in a hot-update module always run through the interpreter:
        // baseline AOT code for an instance may embed baseline layouts or direct calls that are
        // invalidated by hot-update changes, and the diff table is defined per method definition.
        if (method->generic_method != nullptr)
        {
            return nullptr;
        }
        uint32_t baseline_token = 0;
        if (!Dhe::get_aot_baseline_method_token(module, method->token, &baseline_token))
        {
            return nullptr;
        }
        lookup_token = baseline_token;
    }
    if (method->generic_method != nullptr)
    {
        const RtAotGenericMethodData* generic_data =
            find_aot_generic_method_impl(module, lookup_token, method->generic_method->generic_context.class_inst,
                                         method->generic_method->generic_context.method_inst);
        return generic_data != nullptr ? &generic_data->method_data : nullptr;
    }
    if (method->generic_container != nullptr || method->parent->generic_container != nullptr)
    {
        return nullptr;
    }
    const RtAotMethodDefData* aotMethodDefData = find_aot_method_def_impl(module, lookup_token);
    if (aotMethodDefData == nullptr)
    {
        return nullptr;
    }
    return aotMethodDefData;
}

namespace
{
bool aot_generic_inst_matches(RtModuleDef* mod, const RtAotTypeDesc* desc_args, uint32_t desc_count, const RtGenericInst* inst)
{
    if (desc_count == 0)
    {
        return inst == nullptr;
    }
    if (inst == nullptr || desc_args == nullptr || inst->generic_arg_count != desc_count)
    {
        return false;
    }
    for (uint32_t i = 0; i < desc_count; ++i)
    {
        const RtTypeSig* resolved = codegen::resolve_aot_type_desc(mod, &desc_args[i]);
        if (resolved == nullptr)
        {
            return false;
        }
        if (!MetadataCompare::is_typesig_equal_ignore_attrs(resolved, inst->generic_args[i], false))
        {
            return false;
        }
    }
    return true;
}
} // namespace

const RtAotGenericMethodData* AotModule::find_aot_generic_method_impl(const RtModuleDef* module, EncodedTokenId token, const RtGenericInst* class_inst,
                                                                      const RtGenericInst* method_inst)
{
    const RtAotModuleData* aotModuleData = module->get_aot_module_data();
    if (aotModuleData == nullptr || aotModuleData->generic_method_entry_count == 0)
    {
        return nullptr;
    }
    const RtAotGenericMethodData* entries = aotModuleData->generic_method_entries;
    uint32_t count = aotModuleData->generic_method_entry_count;
    uint32_t left = 0;
    uint32_t right = count;
    while (left < right)
    {
        uint32_t mid = left + (right - left) / 2;
        if (entries[mid].token < token)
        {
            left = mid + 1;
        }
        else
        {
            right = mid;
        }
    }
    RtModuleDef* mod = const_cast<RtModuleDef*>(module);
    for (uint32_t i = left; i < count && entries[i].token == token; ++i)
    {
        const RtAotGenericMethodData& entry = entries[i];
        if (aot_generic_inst_matches(mod, entry.class_args, entry.class_arg_count, class_inst) &&
            aot_generic_inst_matches(mod, entry.method_args, entry.method_arg_count, method_inst))
        {
            return &entry;
        }
    }
    return nullptr;
}

const RtAotMethodDefData* AotModule::find_aot_method_def_impl(const RtModuleDef* module, EncodedTokenId token)
{
    const RtAotModuleData* aotModuleData = module->get_aot_module_data();
    if (aotModuleData == nullptr || aotModuleData->method_def_entry_count == 0)
    {
        return nullptr;
    }
    const RtAotMethodDefData* entries = aotModuleData->method_def_entries;
    uint32_t count = aotModuleData->method_def_entry_count;
    uint32_t left = 0;
    uint32_t right = count;
    while (left < right)
    {
        uint32_t mid = left + (right - left) / 2;
        EncodedTokenId cur_token = entries[mid].token;
        if (cur_token < token)
        {
            left = mid + 1;
        }
        else if (cur_token > token)
        {
            right = mid;
        }
        else
        {
            return &entries[mid];
        }
    }
    return nullptr;
}

const RtAotMethodMonoPInvokeCallbackData* AotModule::find_mono_pinvoke_callback_method(const RtModuleDef* module, EncodedTokenId token)
{
    const RtAotModuleData* aotModuleData = module->get_aot_module_data();
    if (aotModuleData == nullptr || aotModuleData->mono_pinvoke_callback_entry_count == 0)
    {
        return nullptr;
    }
    const RtAotMethodMonoPInvokeCallbackData* entries = aotModuleData->mono_pinvoke_callback_entries;
    uint32_t count = aotModuleData->mono_pinvoke_callback_entry_count;
    uint32_t left = 0;
    uint32_t right = count;
    while (left < right)
    {
        uint32_t mid = left + (right - left) / 2;
        EncodedTokenId cur_token = entries[mid].token;
        if (cur_token < token)
        {
            left = mid + 1;
        }
        else if (cur_token > token)
        {
            right = mid;
        }
        else
        {
            return &entries[mid];
        }
    }
    return nullptr;
}

} // namespace metadata
} // namespace leanclr