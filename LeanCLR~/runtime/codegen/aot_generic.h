#pragma once

#include "metadata/rt_metadata.h"

namespace leanclr
{
namespace codegen
{
// AOT generic support: resolve RtAotTypeDesc to canonical type signatures / generic instances / inflated generic method info
const metadata::RtTypeSig* resolve_aot_type_desc(metadata::RtModuleDef* mod, const metadata::RtAotTypeDesc* desc);
const metadata::RtGenericInst* resolve_aot_generic_inst_args(metadata::RtModuleDef* mod, const metadata::RtAotTypeDesc* args, uint32_t count);
const metadata::RtMethodInfo* resolve_generic_method_instance(metadata::RtModuleDef* mod, uint32_t method_token,
                                                              const metadata::RtAotTypeDesc* class_args, uint32_t class_arg_count,
                                                              const metadata::RtAotTypeDesc* method_args, uint32_t method_arg_count);
} // namespace codegen
} // namespace leanclr
