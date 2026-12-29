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
#include <string>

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
    bool skip_ = false;
};

// ---- command entry points ----------------------------------------------------
void command_function(const std::string& args);
void command_endfunc(const std::string& args);

} // namespace dottalk::dotscript
