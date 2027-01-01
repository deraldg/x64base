// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: DotScript function capture, execution and the seams the readers and commands use
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// include/cli/dotscript_functions.hpp
//
// The seams between the DotScript function runtime (AIF-218, M2) and the
// readers, the dispatcher and the commands that evaluate expressions.

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "xexpr/array_value.hpp"

namespace xbase { class DbArea; }

namespace dottalk::dotscript {

enum class ReaderKind {
    Capture,   // DOTSCRIPT and the shell loop: definitions are captured (F37)
    NoCapture, // TEST, init and shutdown scripts: refused, body skipped (F37)
    Block      // a replayed SCAN/LOOP/WHILE/UNTIL body: refused, body skipped
};

// One running reader. Readers nest; each keeps its own capture state.
class FunctionReader {
public:
    FunctionReader(ReaderKind kind, std::string file = {});
    ~FunctionReader();
    FunctionReader(const FunctionReader&) = delete;
    FunctionReader& operator=(const FunctionReader&) = delete;

    void at_line(std::size_t line);
    bool capturing() const;
    // Capture readers call this before their own handling of a line. True: the
    // line was taken into the open definition and must not run.
    bool take(const std::string& line);
    // F38: an open definition at the end of the reader is discarded.
    void finish();

    struct State;
private:
    State* state_;
};

// How many calls are active now: those of DotScript, and those of Dot programs
// that wait for a file they started with DO (AIF-224).
std::size_t active_call_depth();

// Held by a Dot program while a file that it started runs.
class WaitingDotCalls {
public:
    explicit WaitingDotCalls(std::size_t calls);
    ~WaitingDotCalls();
    WaitingDotCalls(const WaitingDotCalls&) = delete;
    WaitingDotCalls& operator=(const WaitingDotCalls&) = delete;
private:
    std::size_t calls_;
};

// The values of DO <file> WITH <value>[, <value>...]. False when one could not be
// worked out; that is reported already.
bool with_values(xbase::DbArea& area, const std::string& raw, std::vector<dottalk::array::Value>& out);

// The file given to --script, for the shell loop's reader.
void set_shell_script_file(const std::string& file);
const std::string& shell_script_file();

// Wraps one dispatch. True from skip(): the line belongs to a refused
// definition in a reader without capture and must not run.
class DispatchScope {
public:
    explicit DispatchScope(const std::string& line);
    ~DispatchScope();
    DispatchScope(const DispatchScope&) = delete;
    DispatchScope& operator=(const DispatchScope&) = delete;
    bool skip() const noexcept { return skip_; }
private:
    void enter_dispatch(const std::string& line);
    void leave_dispatch();
    bool entered_ = false;
    bool skip_ = false;
    bool saved_allowed_ = false;
    void* saved_journal_ = nullptr;
    std::string saved_command_;
};

// Called by the dispatcher after macro expansion, before the registry.
// True: the line was handled here -- a call statement NAME(args) (F9), or a
// refusal of a user call in a context v1 does not allow (FQ3).
bool handle_routed_line(xbase::DbArea& area, const std::string& command, const std::string& line);

// FQ3: true (and reported) when a loop condition calls a user function.
bool refuse_condition(const std::string& condition, const std::string& context);

// ---- command entry points ----------------------------------------------------
void command_function(const std::string& args);
void command_endfunc(const std::string& args);

void command_local(const std::string& args);
void command_return(xbase::DbArea& area, const std::string& args);

// ---- M6: opt-in DEFFN / DEFCMD promotion (F45-F47) ---------------------------
struct FunctionDef;

// True when rest starts with <name>(... (parenthesis directly after the name).
bool is_optin_def_syntax(const std::string& rest);

// Define an opt-in DEFFN: <name>([$p1[, ...]]) = <expression>.
void define_optin_deffn(const std::string& rest);

// Parse an opt-in DEFCMD: <name>([$p1[, ...]]) = <command line>.
// Returns null on syntax error (already reported).
std::shared_ptr<const FunctionDef> parse_optin_defcmd(const std::string& rest,
                                                      std::string& out_name,
                                                      std::string& out_display);

// Execute a parsed opt-in DEFCMD in a frame with comma-separated argument expressions.
void run_optin_defcmd(xbase::DbArea& area,
                      const std::shared_ptr<const FunctionDef>& def,
                      const std::string& raw_args);
} // namespace dottalk::dotscript
