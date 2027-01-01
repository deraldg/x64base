// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the DotScript call stack: frames, parameter binding, RETURN value and the depth cap
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// include/cli/dotscript_frames.hpp
//
// Core frames for DotScript functions (AIF-218, build plan M2 slice 1).
// Normative: docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md (F-numbers below).
//
// This is the mechanism only. It runs no body line and prints nothing; the
// executor in src/cli/dotscript_functions.cpp drives it. Frames live on the
// heap, so the depth of a DotScript call chain does not depend on the C++ stack.

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "dottalk/build_vectors.hpp"
#include "xexpr/var_store.hpp"

namespace dottalk::dotscript {

// D4, F33: the most frames that may be active at once. Driven by the build-vector authority.
inline constexpr std::size_t kDotScriptMaxCallDepth = dottalk::build::dotscript_max_call_depth;

// M4: the most DOTSCRIPT runs that may be active at once, the outermost
// included. Same discipline as the call cap, and a separate count: a function
// call uses no script depth. Subscripts still nest on the C++ stack, so this
// cap is far below the call cap. The default of 16 is final (owner, 2026-12-31).
inline constexpr std::size_t kDotScriptMaxScriptDepth = dottalk::build::dotscript_max_script_depth;

// M6 (review #2218): the most opt-in DEFCMD runs that may be active at once.
// Each nested opt-in DEFCMD run re-enters the dispatcher on the C++ stack, so
// this cap is small enough to be safe on a 1 MB stack (the Windows default).
inline constexpr std::size_t kDotScriptMaxDefCmdDepth = dottalk::build::dotscript_max_defcmd_depth;

// Where a line came from. An empty file means the prompt.
struct SourceSite {
    std::string file;
    std::size_t line = 0;
};

// Who made a definition. F39, F50: one namespace, kinds kept apart.
enum class FunctionOrigin {
    Function,   // FUNCTION ... ENDFUNC
    DefFn,      // opt-in DEFFN <name>(...) = <expr> (M6, F46)
    DefCmd      // opt-in DEFCMD <name>(...) = <command> (M6, F47)
};

const char* origin_name(FunctionOrigin origin);

struct BodyLine {
    std::string text;
    std::size_t line = 0;
};

// F36: one filed definition. Immutable once filed, so a running call keeps
// the body it started with when the name is defined again (F29).
struct FunctionDef {
    std::string name;                  // upper case
    std::vector<std::string> params;   // upper case, without the sigil
    std::vector<BodyLine> body;
    std::vector<std::size_t> block_end;   // M4: closer of the loop opened at [i], else npos
    SourceSite defined_at;
    FunctionOrigin origin = FunctionOrigin::Function;
};

using FunctionRef = std::shared_ptr<const FunctionDef>;

// F32: one active call. Its locals are the matching scope of the VarStore.
struct Frame {
    FunctionRef function;
    SourceSite call_site;
    std::size_t if_depth = 0;    // IF levels open when the frame began
    std::size_t pc = 0;          // next body line
    Value result;                // NIL until RETURN sets it (F25)
    bool returned = false;
    bool failed = false;         // the call ends without a value (F55)
    std::string failure;
};

enum class EnterStatus { Ok, ParamCount, Depth };

class CallStack {
public:
    explicit CallStack(VarStore& vars) : vars_(vars) {}
    CallStack(const CallStack&) = delete;
    CallStack& operator=(const CallStack&) = delete;

    // Checks arity (F15) and depth (F33) BEFORE anything is allocated (F34),
    // then opens a frame and binds each argument as a local (F12, F16).
    // Binding copies the Value: scalars by value, an array by shared reference.
    EnterStatus check(const FunctionDef& function, std::size_t argc) const;
    EnterStatus enter(FunctionRef function, std::vector<Value> args,
                      SourceSite call_site, std::size_t if_depth);

    // Closes the innermost frame and drops its locals.
    Frame leave();

    // F19: a new local, NIL. False if this frame already holds the name.
    bool declare_local(const std::string& name);

    // F24: set the result of the innermost frame and mark it finished.
    void set_return(Value v);

    std::size_t depth() const noexcept { return frames_.size(); }
    std::size_t outside = 0;   // open calls of Dot programs; they count toward the limit (AIF-224)
    bool empty() const noexcept { return frames_.empty(); }
    Frame& top() { return frames_.back(); }
    const Frame& top() const { return frames_.back(); }
    const std::vector<Frame>& frames() const noexcept { return frames_; }
    std::size_t active_count(const std::string& name) const;

private:
    VarStore& vars_;
    std::vector<Frame> frames_;
};

} // namespace dottalk::dotscript
