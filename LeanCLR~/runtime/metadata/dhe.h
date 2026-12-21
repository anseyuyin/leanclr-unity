#pragma once

#include "core/rt_base.h"
#include "metadata/module_def.h"

namespace leanclr
{
namespace metadata
{

// Differential Hybrid Execution (DHE) runtime support.
// A hot-update assembly is loaded in place of the baseline assembly while the baseline AOT
// module data is attached by module name. The diff table maps baseline metadata tokens used by
// AOT code to hot metadata tokens, and decides which hot methods may keep using baseline AOT code.
class Dhe
{
  public:
    // Parse a .dhe runtime diff table and register it for its module name.
    static RtResultVoid load_runtime_diff_text(const char* text, size_t length);

    // True when a diff table has been registered for the module name.
    static bool is_hot_module(const RtModuleDef* mod);

    // Translate a baseline token embedded in AOT code to the corresponding token in the hot module.
    // Returns the input token unchanged when the module is not a hot module or no mapping exists.
    static uint32_t translate_aot_token(const RtModuleDef* mod, uint32_t baseline_token);

    // For a hot method token, return true and the baseline token when the method is unchanged and
    // eligible to bind to baseline AOT code; returns false for changed/added methods (interpreted).
    static bool get_aot_baseline_method_token(const RtModuleDef* mod, uint32_t hot_token, uint32_t* out_baseline_token);

    // Record method binding decisions for AOT hit-rate statistics.
    static void record_bind(const RtModuleDef* mod, bool bound_to_aot);
    static void print_stats();
    static void reset();
};

} // namespace metadata
} // namespace leanclr
