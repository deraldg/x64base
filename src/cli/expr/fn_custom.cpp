// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: runtime-def-family
// owner: member.derald
// status: supported

// src/cli/expr/fn_custom.cpp
//
// Runtime custom-function registry (RUNTIME_DEF_FAMILY lane).
// A live, session-scoped map of name -> CustomFnEntry, consulted by the expression
// evaluators (value_eval.cpp, rhs_eval.cpp) as a fourth function group after the three
// static builtin tables. See include/cli/expr/fn_custom.hpp.

#include "cli/expr/fn_custom.hpp"

#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"

#include <cctype>
#include <map>
#include <utility>

namespace dottalk::expr {

namespace {

std::string to_upper(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

// Live registry singleton. std::map keeps names sorted (for custom_fn_names) and keeps
// element pointers/references stable across insert/erase of other keys.
std::map<std::string, CustomFnEntry>& store()
{
    static std::map<std::string, CustomFnEntry> s;
    return s;
}

std::size_t g_user_count = 0;
UserFnHooks& hooks() { static UserFnHooks h; return h; }
bool g_user_allowed = false;
UserCallJournal* g_journal = nullptr;

bool ident_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool ident_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

} // namespace

bool register_custom_fn(const std::string& name,
                        int minArgs,
                        int maxArgs,
                        std::function<std::string(const std::vector<std::string>&)> eval)
{
    const std::string key = to_upper(name);
    if (key.empty() || !eval) return false;
    if (maxArgs < minArgs) maxArgs = minArgs;
    {
        const auto it = store().find(key);
        if (it != store().end() && it->second.host) return false;   // never replace a host function
        if (it != store().end() && it->second.user) {
            if (it->second.user->origin != "DEFFN") return false;   // never replace a FUNCTION (AIF-218 F50)
            --g_user_count;                                         // redefining DEFFN within its own kind
        }
    }

    CustomFnEntry entry;
    entry.name = key;
    entry.minArgs = minArgs;
    entry.maxArgs = maxArgs;
    entry.eval = std::move(eval);

    store()[key] = std::move(entry);
    return true;
}

bool register_host_fn(const std::string& name,
                      int minArgs,
                      int maxArgs,
                      std::function<std::string(const std::vector<std::string>&)> eval)
{
    const std::string key = to_upper(name);
    if (key.empty() || !eval) return false;
    if (maxArgs < minArgs) maxArgs = minArgs;
    CustomFnEntry entry;
    entry.name = key;
    entry.minArgs = minArgs;
    entry.maxArgs = maxArgs;
    entry.eval = std::move(eval);
    entry.host = true;
    {
        const auto it = store().find(key);
        if (it != store().end() && it->second.user) --g_user_count;
    }
    store()[key] = std::move(entry);
    return true;
}

bool unregister_custom_fn(const std::string& name)
{
    auto& s = store();
    const auto it = s.find(to_upper(name));
    if (it == s.end() || it->second.host || it->second.user) return false;
    s.erase(it);
    return true;
}

const CustomFnEntry* find_custom_fn(const std::string& nameUpper)
{
    auto& s = store();
    const auto it = s.find(to_upper(nameUpper));
    return (it == s.end() || it->second.user) ? nullptr : &it->second;
}

std::vector<std::string> custom_fn_names()
{
    std::vector<std::string> names;
    for (const auto& kv : store()) {
        if (kv.second.host) continue;                                        // host functions list as builtins
        if (!kv.second.user || kv.second.user->origin == "DEFFN")            // F49: DEFFN LIST lists DEFFN only
            names.push_back(kv.first);
    }
    return names;
}

bool is_builtin_fn(const std::string& nameUpper)
{
    const std::string key = to_upper(nameUpper);
    if (const auto* h = find_custom_fn(key)) {
        if (h->host) return true;
    }

    const auto* s = string_fn_specs();
    for (std::size_t i = 0; i < string_fn_specs_count(); ++i) {
        if (key == s[i].name) return true;
    }
    const auto* d = date_fn_specs();
    for (std::size_t i = 0; i < date_fn_specs_count(); ++i) {
        if (key == d[i].name) return true;
    }
    const auto* n = numeric_fn_specs();
    for (std::size_t i = 0; i < numeric_fn_specs_count(); ++i) {
        if (key == n[i].name) return true;
    }
    const auto* e = error_fn_specs();
    for (std::size_t i = 0; i < error_fn_specs_count(); ++i) {
        if (key == e[i].name) return true;
    }
    return false;
}

bool register_user_fn(UserFnEntry entry)
{
    const std::string key = to_upper(entry.name);
    if (key.empty()) return false;
    auto& s = store();
    const auto it = s.find(key);
    if (it != s.end()) {
        if (it->second.host) return false;
        if (it->second.user) {
            if (it->second.user->origin != entry.origin) return false;
        } else {
            if (entry.origin != "DEFFN") return false;   // F50: FUNCTION cannot take a legacy DEFFN name
            ++g_user_count;                              // redefining legacy DEFFN -> opt-in DEFFN
        }
    } else {
        ++g_user_count;
    }
    entry.name = key;
    CustomFnEntry slot;
    slot.name = key;
    slot.minArgs = slot.maxArgs = entry.arity;
    slot.user = std::make_shared<const UserFnEntry>(std::move(entry));
    s[key] = std::move(slot);
    return true;
}

bool unregister_user_fn(const std::string& name, const std::string& origin)
{
    auto& s = store();
    const auto it = s.find(to_upper(name));
    if (it == s.end() || !it->second.user || it->second.user->origin != origin) return false;
    s.erase(it);
    --g_user_count;
    return true;
}

std::shared_ptr<const UserFnEntry> find_user_fn(const std::string& name)
{
    if (g_user_count == 0) return nullptr;
    auto& s = store();
    const auto it = s.find(to_upper(name));
    return it == s.end() ? nullptr : it->second.user;
}

std::vector<std::shared_ptr<const UserFnEntry>> user_fns()
{
    std::vector<std::shared_ptr<const UserFnEntry>> out;
    for (const auto& kv : store())
        if (kv.second.user) out.push_back(kv.second.user);
    return out;
}

bool any_user_fn() noexcept { return g_user_count != 0; }

std::string user_call_in(const std::string& text)
{
    if (g_user_count == 0 || text.find('(') == std::string::npos) return {};
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '"' || c == '\'') {
            for (++i; i < text.size(); ++i) {
                if (text[i] != c) continue;
                if (i + 1 < text.size() && text[i + 1] == c) { ++i; continue; }
                break;
            }
            ++i;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '$') {
            ++i;
            while (i < text.size() && (ident_char(text[i]) || text[i] == '$')) ++i;
            continue;
        }
        if (!ident_start(c)) { ++i; continue; }
        std::size_t j = i + 1;
        while (j < text.size() && ident_char(text[j])) ++j;
        std::size_t k = j;
        while (k < text.size() && std::isspace(static_cast<unsigned char>(text[k]))) ++k;
        if (k < text.size() && text[k] == '(') {
            if (auto f = find_user_fn(text.substr(i, j - i))) return f->name;
        }
        i = j;
    }
    return {};
}

void set_user_fn_hooks(UserFnHooks h) { hooks() = std::move(h); }
const UserFnHooks& user_fn_hooks() noexcept { return hooks(); }

UserCallScope::UserCallScope(bool allowed) : saved_(g_user_allowed) { g_user_allowed = allowed; }
UserCallScope::~UserCallScope() { g_user_allowed = saved_; }
bool user_calls_allowed() noexcept { return g_user_allowed; }
void set_user_calls_allowed(bool allowed) noexcept { g_user_allowed = allowed; }

std::string refuse_user_call(const std::string& name, const std::string& context)
{
    if (hooks().refuse) return hooks().refuse(name, context);
    return name + ": " + context;
}

void arm_user_call_journal(UserCallJournal* journal) noexcept { g_journal = journal; }
UserCallJournal* armed_user_call_journal() noexcept { return g_journal; }
bool user_call_suspended() noexcept { return g_journal && g_journal->suspended; }

} // namespace dottalk::expr
