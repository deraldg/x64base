// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: runtime-def-family
// owner: member.derald
// status: supported

#pragma once
// include/cli/expr/fn_custom.hpp
//
// DotTalk++ runtime custom-function seam (RUNTIME_DEF_FAMILY lane).
//
// Sibling to fn_string / fn_date / fn_numeric, but with two key differences:
//   - it is a LIVE, runtime-mutable registry (not a static BuiltinFnSpec[] table);
//   - its entry carries a real body via std::function (not a raw function pointer),
//     so a runtime-defined body (DEFFN / custom field-type accessor) can be captured.
//
// The expression evaluators (value_eval.cpp, rhs_eval.cpp) consult this registry as a
// fourth group, after the three static builtin tables. Registering a name here makes it
// resolvable inside ? / CALC / WHERE immediately, with no rebuild.

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "xexpr/array_value.hpp"

namespace xbase { class DbArea; }

namespace dottalk::expr {

// AIF-218 (F39): a user function with a real body. The registry keeps it in the
// same map as the text entries; the CLI executor installs the hooks below, so
// builds without that executor (the GUI) never hold one.
struct UserFnEntry {
    std::string name;      // normalized UPPER
    std::string origin;    // FUNCTION (DEFFN later, M6)
    int arity = 0;
    std::shared_ptr<const void> definition;   // owned by the executor
};

struct UserFnHooks {
    // Runs one call. False: the call ended without a value and `error` says why.
    std::function<bool(const UserFnEntry&, std::vector<dottalk::array::Value>,
                       xbase::DbArea*, dottalk::array::Value&, std::string&)> call;
    // Reports FUNC_CALL_CONTEXT and returns its text.
    std::function<std::string(const std::string& name, const std::string& context)> refuse;
};

struct CustomFnEntry {
    std::string name;      // normalized UPPER
    int minArgs = 0;
    int maxArgs = 0;
    std::function<std::string(const std::vector<std::string>& argv)> eval;
    bool host = false;     // registered by the program at start (AGENT, AIF-204 A4):
                           // counts as a builtin, so DEFFN and UNDEFFN leave it alone
    std::shared_ptr<const UserFnEntry> user;   // set: a typed entry, hidden from find_custom_fn
};

// Register (or redefine) a runtime custom function. Name is normalized to UPPER.
// Returns false only if the name is empty or eval is null.
bool register_custom_fn(const std::string& name,
                        int minArgs,
                        int maxArgs,
                        std::function<std::string(const std::vector<std::string>&)> eval);

// Remove a runtime custom function. Returns true if one was erased.
// A function the program itself registers at start because it needs the CLI
// (workareas, agents), which the static builtin tables, shared with the SQL
// core, cannot reach. It is a builtin to DEFFN/UNDEFFN and to is_builtin_fn.
bool register_host_fn(const std::string& name,
                      int minArgs,
                      int maxArgs,
                      std::function<std::string(const std::vector<std::string>&)> eval);

bool unregister_custom_fn(const std::string& name);

// Lookup by (case-insensitive) name. Returns nullptr if not registered.
// The pointer is valid until the entry is unregistered/overwritten.
const CustomFnEntry* find_custom_fn(const std::string& nameUpper);

// Names of all registered custom functions (for DEFFN LIST), sorted.
std::vector<std::string> custom_fn_names();

// True if the name collides with a compiled-in builtin (string/date/numeric).
// Used by DEFFN to refuse shadowing a real builtin function.
bool is_builtin_fn(const std::string& nameUpper);

// ---- Typed user functions (AIF-218) ------------------------------------------
// find_custom_fn, custom_fn_names and unregister_custom_fn see text entries
// only, and register_custom_fn does not replace a typed entry (F48-F50).

// Adds a typed entry, or replaces one of the same origin (or a legacy DEFFN
// when origin is "DEFFN", F50). False on a conflict.
bool register_user_fn(UserFnEntry entry);
// Removes a typed entry only if its origin matches (F48).
bool unregister_user_fn(const std::string& name, const std::string& origin);
// The returned pointer keeps the entry alive across a redefinition (F29).
std::shared_ptr<const UserFnEntry> find_user_fn(const std::string& name);
std::vector<std::shared_ptr<const UserFnEntry>> user_fns();   // sorted by name
bool any_user_fn() noexcept;

// Name of the first typed user function called in `text` (outside quotes), or "".
std::string user_call_in(const std::string& text);

void set_user_fn_hooks(UserFnHooks hooks);
const UserFnHooks& user_fn_hooks() noexcept;

// FQ3: user calls are refused everywhere except inside an allowed scope.
class UserCallScope {
public:
    explicit UserCallScope(bool allowed);
    ~UserCallScope();
    UserCallScope(const UserCallScope&) = delete;
    UserCallScope& operator=(const UserCallScope&) = delete;
private:
    bool saved_;
};
bool user_calls_allowed() noexcept;
void set_user_calls_allowed(bool allowed) noexcept;
std::string refuse_user_call(const std::string& name, const std::string& context);

// F35, F40: lets the executor run a nested call on its own stack. While a
// journal is armed, the evaluator records each finished operand; at a user call
// with no result yet it stops, and the statement is evaluated again once the
// executor has put the result here. Recorded operands are not evaluated twice.
struct UserCallJournal {
    std::shared_ptr<void> operands;               // evaluator-private
    std::shared_ptr<void> statement;              // command-private: what a statement of several expressions has finished
    bool suspended = false;
    std::size_t at = 0;                           // evaluator position of the pending call
    std::shared_ptr<const UserFnEntry> pending;
    std::vector<dottalk::array::Value> args;
    bool delivered = false;
    bool ok = false;
    dottalk::array::Value result;
    std::string error;
};
void arm_user_call_journal(UserCallJournal* journal) noexcept;
UserCallJournal* armed_user_call_journal() noexcept;
// True when the evaluation just made stopped to wait for a nested call.
bool user_call_suspended() noexcept;

} // namespace dottalk::expr
