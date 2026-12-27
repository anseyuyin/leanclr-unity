#include "metadata/dhe.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include "metadata/metadata_name.h"
#include "utils/hashmap.h"
#include "utils/string_builder.h"

namespace leanclr
{
namespace metadata
{

namespace
{

struct TokenPair
{
    uint32_t from;
    uint32_t to;
};

struct ModuleDiff
{
    std::string module_name;
    std::string baseline_sha1;
    std::string hot_sha1;
    std::vector<TokenPair> type_def_map;
    std::vector<TokenPair> type_ref_map;
    std::vector<TokenPair> type_spec_map;
    std::vector<TokenPair> method_def_map;
    std::vector<TokenPair> field_def_map;
    std::vector<TokenPair> member_ref_map;
    std::vector<TokenPair> method_spec_map;
    std::vector<TokenPair> user_string_map;
    std::vector<TokenPair> aot_method_map; // hot method token -> baseline method token
    std::vector<std::string> trace;        // per-method bind decisions
    uint32_t aot_bound;
    uint32_t interp_bound;

    ModuleDiff() : aot_bound(0), interp_bound(0)
    {
    }
};

utils::HashMap<std::string, ModuleDiff> s_module_diffs;

bool token_pair_less(const TokenPair& a, const TokenPair& b)
{
    if (a.from != b.from)
    {
        return a.from < b.from;
    }
    return a.to < b.to;
}

std::string format_stats_line(const ModuleDiff& diff)
{
    char line[512];
    uint32_t total = diff.aot_bound + diff.interp_bound;
    double rate = total > 0 ? (100.0 * static_cast<double>(diff.aot_bound) / static_cast<double>(total)) : 0.0;
    std::snprintf(line, sizeof(line), "dhe-stats: module=%s aot=%u interp=%u rate=%.1f%%", diff.module_name.c_str(), diff.aot_bound,
                  diff.interp_bound, rate);
    return line;
}

void log_dhe_line(const std::string& line)
{
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "LCDHE", "%s", line.c_str());
#else
    (void)line;
#endif
}

uint32_t lookup_sorted(const std::vector<TokenPair>& pairs, uint32_t from)
{
    size_t lo = 0;
    size_t hi = pairs.size();
    while (lo < hi)
    {
        size_t mid = lo + (hi - lo) / 2;
        if (pairs[mid].from < from)
        {
            lo = mid + 1;
        }
        else if (pairs[mid].from > from)
        {
            hi = mid;
        }
        else
        {
            return pairs[mid].to;
        }
    }
    return 0;
}

std::string trim_line(const std::string& line)
{
    size_t start = 0;
    size_t end = line.size();
    while (start < end && (line[start] == ' ' || line[start] == '\t' || line[start] == '\r'))
    {
        ++start;
    }
    while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t' || line[end - 1] == '\r'))
    {
        --end;
    }
    return line.substr(start, end - start);
}

bool parse_hex_token(const char* p, const char** out_end, uint32_t* out_token)
{
    while (*p == ' ' || *p == '\t')
    {
        ++p;
    }
    if (*p == 0)
    {
        return false;
    }
    char* end = nullptr;
    unsigned long value = std::strtoul(p, &end, 16);
    if (end == p)
    {
        return false;
    }
    *out_end = end;
    *out_token = static_cast<uint32_t>(value);
    return true;
}

} // namespace

RtResultVoid Dhe::load_runtime_diff_text(const char* text, size_t length)
{
    if (text == nullptr)
    {
        RET_ERR(RtErr::ArgumentNull);
    }
    ModuleDiff diff;
    bool has_module = false;
    size_t pos = 0;
    while (pos < length)
    {
        size_t line_end = pos;
        while (line_end < length && text[line_end] != '\n')
        {
            ++line_end;
        }
        std::string line = trim_line(std::string(text + pos, line_end - pos));
        pos = line_end < length ? line_end + 1 : length;
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        if (line == "DHE1")
        {
            continue;
        }
        if (line.compare(0, 7, "module ") == 0)
        {
            diff.module_name = trim_line(line.substr(7));
            has_module = !diff.module_name.empty();
            continue;
        }
        if (line.compare(0, 9, "baseline ") == 0)
        {
            diff.baseline_sha1 = trim_line(line.substr(9));
            continue;
        }
        if (line.compare(0, 4, "hot ") == 0)
        {
            diff.hot_sha1 = trim_line(line.substr(4));
            continue;
        }
        char tag = line[0];
        const char* cursor = line.c_str() + 1;
        uint32_t from_token = 0;
        uint32_t to_token = 0;
        const char* end = nullptr;
        if (!parse_hex_token(cursor, &end, &from_token))
        {
            RET_ERR(RtErr::BadImageFormat);
        }
        if (!parse_hex_token(end, &end, &to_token))
        {
            RET_ERR(RtErr::BadImageFormat);
        }
        TokenPair pair{from_token, to_token};
        switch (tag)
        {
        case 'T':
            diff.type_def_map.push_back(pair);
            break;
        case 'R':
            diff.type_ref_map.push_back(pair);
            break;
        case 'S':
            diff.type_spec_map.push_back(pair);
            break;
        case 'M':
            diff.method_def_map.push_back(pair);
            break;
        case 'F':
            diff.field_def_map.push_back(pair);
            break;
        case 'E':
            diff.member_ref_map.push_back(pair);
            break;
        case 'P':
            diff.method_spec_map.push_back(pair);
            break;
        case 'U':
            diff.user_string_map.push_back(pair);
            break;
        case 'A':
            diff.aot_method_map.push_back(pair);
            break;
        default:
            RET_ERR(RtErr::BadImageFormat);
        }
    }
    if (!has_module)
    {
        RET_ERR(RtErr::BadImageFormat);
    }
    std::sort(diff.type_def_map.begin(), diff.type_def_map.end(), token_pair_less);
    std::sort(diff.type_ref_map.begin(), diff.type_ref_map.end(), token_pair_less);
    std::sort(diff.type_spec_map.begin(), diff.type_spec_map.end(), token_pair_less);
    std::sort(diff.method_def_map.begin(), diff.method_def_map.end(), token_pair_less);
    std::sort(diff.field_def_map.begin(), diff.field_def_map.end(), token_pair_less);
    std::sort(diff.member_ref_map.begin(), diff.member_ref_map.end(), token_pair_less);
    std::sort(diff.method_spec_map.begin(), diff.method_spec_map.end(), token_pair_less);
    std::sort(diff.user_string_map.begin(), diff.user_string_map.end(), token_pair_less);
    std::sort(diff.aot_method_map.begin(), diff.aot_method_map.end(), token_pair_less);
    s_module_diffs[diff.module_name] = diff;
#if defined(__ANDROID__)
    {
        char line[256];
        std::snprintf(line, sizeof(line), "dhe-module: module=%s method_map=%u aot_method_map=%u", diff.module_name.c_str(),
                      static_cast<unsigned>(diff.method_def_map.size()), static_cast<unsigned>(diff.aot_method_map.size()));
        log_dhe_line(line);
    }
#endif
    RET_VOID_OK();
}

bool Dhe::is_hot_module(const RtModuleDef* mod)
{
    if (mod == nullptr)
    {
        return false;
    }
    const char* name = mod->get_name_no_ext();
    if (name == nullptr)
    {
        return false;
    }
    return s_module_diffs.find(name) != s_module_diffs.end();
}

uint32_t Dhe::translate_aot_token(const RtModuleDef* mod, uint32_t baseline_token)
{
    if (mod == nullptr)
    {
        return baseline_token;
    }
    const char* name = mod->get_name_no_ext();
    if (name == nullptr)
    {
        return baseline_token;
    }
    auto it = s_module_diffs.find(name);
    if (it == s_module_diffs.end())
    {
        return baseline_token;
    }
    const ModuleDiff& diff = it->second;
    const std::vector<TokenPair>* map = nullptr;
    uint32_t table_id = baseline_token >> 24;
    switch (table_id)
    {
    case 0x02:
        map = &diff.type_def_map;
        break;
    case 0x01:
        map = &diff.type_ref_map;
        break;
    case 0x1B:
        map = &diff.type_spec_map;
        break;
    case 0x06:
        map = &diff.method_def_map;
        break;
    case 0x04:
        map = &diff.field_def_map;
        break;
    case 0x0A:
        map = &diff.member_ref_map;
        break;
    case 0x2B:
        map = &diff.method_spec_map;
        break;
    case 0x70:
        map = &diff.user_string_map;
        break;
    default:
        return baseline_token;
    }
    uint32_t mapped = lookup_sorted(*map, baseline_token);
    return mapped != 0 ? mapped : baseline_token;
}

bool Dhe::get_aot_baseline_method_token(const RtModuleDef* mod, uint32_t hot_token, uint32_t* out_baseline_token)
{
    if (mod == nullptr)
    {
        return false;
    }
    const char* name = mod->get_name_no_ext();
    if (name == nullptr)
    {
        return false;
    }
    auto it = s_module_diffs.find(name);
    if (it == s_module_diffs.end())
    {
        return false;
    }
    uint32_t mapped = lookup_sorted(it->second.aot_method_map, hot_token);
    if (mapped == 0)
    {
        return false;
    }
    if (out_baseline_token != nullptr)
    {
        *out_baseline_token = mapped;
    }
    return true;
}

void Dhe::record_bind(const RtModuleDef* mod, bool bound_to_aot)
{
    if (mod == nullptr)
    {
        return;
    }
    const char* name = mod->get_name_no_ext();
    if (name == nullptr)
    {
        return;
    }
    auto it = s_module_diffs.find(name);
    if (it == s_module_diffs.end())
    {
        return;
    }
    if (bound_to_aot)
    {
        it->second.aot_bound++;
    }
    else
    {
        it->second.interp_bound++;
    }
}

void Dhe::record_method_bind(const RtMethodInfo* method, bool bound_to_aot)
{
    if (method == nullptr || method->parent == nullptr)
    {
        return;
    }
    const RtModuleDef* mod = method->parent->image;
    if (mod == nullptr)
    {
        return;
    }
    const char* name = mod->get_name_no_ext();
    if (name == nullptr)
    {
        return;
    }
    auto it = s_module_diffs.find(name);
    if (it == s_module_diffs.end())
    {
        return;
    }
    if (bound_to_aot)
    {
        it->second.aot_bound++;
    }
    else
    {
        it->second.interp_bound++;
    }
    utils::Utf8StringBuilder sb;
    if (metadata::MetadataName::append_method_full_name_without_params(sb, method, metadata::TypeNameFormat::IL).is_err())
    {
        return;
    }
    std::string line = bound_to_aot ? "dhe-bind: AOT " : "dhe-bind: INTERP ";
    line += sb.get_const_chars();
    it->second.trace.push_back(line);

    // Hot-update method bind decisions are reported on-device once per method. Keep log volume bounded:
    // always report INTERP bindings (changed methods and their dependencies), and only the first
    // kMaxAotBindLogPerModule AOT bindings, plus periodic dhe-stats summaries.
    constexpr uint32_t kMaxAotBindLogPerModule = 128;
    const uint32_t bind_index = it->second.aot_bound + it->second.interp_bound;
    if (!bound_to_aot || bind_index <= kMaxAotBindLogPerModule)
    {
        log_dhe_line(line);
    }
    if (bind_index % 256 == 0)
    {
        log_dhe_line(format_stats_line(it->second));
    }
}

bool Dhe::is_hot_module_by_name(const char* module_name)
{
    if (module_name == nullptr)
    {
        return false;
    }
    return s_module_diffs.find(module_name) != s_module_diffs.end();
}

std::string Dhe::get_stats_text()
{
    std::vector<std::string> names;
    for (auto it = s_module_diffs.begin(); it != s_module_diffs.end(); ++it)
    {
        names.push_back(it->first);
    }
    std::sort(names.begin(), names.end());
    std::string out;
    char line[512];
    for (size_t i = 0; i < names.size(); ++i)
    {
        const ModuleDiff& diff = s_module_diffs[names[i]];
        uint32_t total = diff.aot_bound + diff.interp_bound;
        double rate = total > 0 ? (100.0 * static_cast<double>(diff.aot_bound) / static_cast<double>(total)) : 0.0;
        std::snprintf(line, sizeof(line), "dhe-stats: module=%s aot=%u interp=%u rate=%.1f%%\n", diff.module_name.c_str(), diff.aot_bound,
                      diff.interp_bound, rate);
        out += line;
    }
    return out;
}

std::string Dhe::get_trace_text()
{
    std::vector<std::string> names;
    for (auto it = s_module_diffs.begin(); it != s_module_diffs.end(); ++it)
    {
        names.push_back(it->first);
    }
    std::sort(names.begin(), names.end());
    std::string out;
    for (size_t i = 0; i < names.size(); ++i)
    {
        const ModuleDiff& diff = s_module_diffs[names[i]];
        for (size_t j = 0; j < diff.trace.size(); ++j)
        {
            out += diff.trace[j];
            out += '\n';
        }
    }
    return out;
}

void Dhe::reset_stats()
{
    for (auto it = s_module_diffs.begin(); it != s_module_diffs.end(); ++it)
    {
        it->second.aot_bound = 0;
        it->second.interp_bound = 0;
        it->second.trace.clear();
    }
}

void Dhe::print_stats()
{
    std::string text = get_stats_text();
    std::fputs(text.c_str(), stdout);
#if defined(__ANDROID__)
    std::vector<std::string> names;
    for (auto it = s_module_diffs.begin(); it != s_module_diffs.end(); ++it)
    {
        names.push_back(it->first);
    }
    std::sort(names.begin(), names.end());
    for (size_t i = 0; i < names.size(); ++i)
    {
        log_dhe_line(format_stats_line(s_module_diffs[names[i]]));
    }
#endif
}

void Dhe::reset()
{
    s_module_diffs.clear();
}

} // namespace metadata
} // namespace leanclr
