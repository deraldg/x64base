// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <string>
#include <filesystem>
#include <utility>
#include <vector>

namespace xbase { class DbArea; class XBaseEngine; }

// Non-owning engine binding for a prompt or a serialized embedded host.
// The host must unbind before destroying its engine; commands share this engine.
void shell_bind_engine(xbase::XBaseEngine* engine) noexcept;

// Dispatch a single command line through the registered CLI.
// Returns true if a command handler was found and executed, false otherwise.
bool shell_dispatch(xbase::DbArea& area, const std::string& line);

// Public API expected by dispatch_shim + tests.
// This must be a real (linkable) symbol, not just an inline wrapper.
bool shell_dispatch_line(xbase::DbArea& area, const std::string& line);

// Canonical shell execution entry: preprocesses one raw line and dispatches it.
// This is the shared path for prompt, DOTSCRIPT, TEST, and helper replays.
bool shell_execute_line(xbase::DbArea& area, const std::string& rawLine);

// Pre-expand &macros once using shell_execute_line's exact rules (skipping
// comments, suppressed IF branches, and SET/SHOW/CLEAR VAR[!]). Returns true
// when macro expansion ran and wrote the expanded line to out.
bool shell_preexpand_line(const std::string& rawLine, std::string& out);

// Execute a line whose &macros were already expanded by shell_preexpand_line.
bool shell_execute_expanded_line(xbase::DbArea& area, const std::string& expandedLine);

// Legacy compatibility for older callers that used a void helper.
// Kept as a different name to avoid return-type conflicts.
inline void shell_dispatch_line_void(xbase::DbArea& area, const std::string& line) {
    (void)shell_dispatch_line(area, line);
}

// DotScript/Test script execution context helpers.
// These support nested subscript composition with relative path resolution.
bool shell_script_push(const std::filesystem::path& scriptFile, bool as_subscript, std::string* err = nullptr);
void shell_script_pop();
bool shell_script_active();
bool shell_script_in_subscript();
std::filesystem::path shell_script_current_dir();
// ONE SEARCH ORDER, AT THE PROMPT AND INSIDE A SCRIPT (AIF-145 script side,
// owner rulings S-1..S-3, 2026-12-09):
//   - absolute path: exact;
//   - ./ or ../ inside a script: relative to that script's folder;
//   - other qualified relative path (has a folder part): relative to DATA;
//   - bare name: the calling script's own folder (inside a script), then the
//     SCRIPTS slot, then the default DATA/scripts. First existing file wins.
// A missing extension means .dts. When a bare name exists in more than one of
// those places the first is run and the others are reported as shadowed.
struct ScriptResolution {
    std::filesystem::path chosen;               // the file DO would run, or the first candidate when none exists
    bool found = false;
    std::string rule;                           // "absolute", "qualified (DATA)", "bare name"
    std::vector<std::pair<std::string, std::filesystem::path>> tried;   // (rung, path) in order
    std::vector<std::filesystem::path> shadowed;                        // other existing candidates
};
ScriptResolution shell_resolve_script(const std::string& token);
std::filesystem::path shell_resolve_script_path(const std::string& token);

// AIF-220 (owner decision 2026-12-30): DO stays the shortcut DO -> DOTSCRIPT.
// Shortcut expansion replaces the first token, so the runner cannot see which
// word was typed. Each entry point that expands a shortcut records that word
// here before expansion and restores the previous word afterwards (RAII), so a
// nested script line does not inherit its caller's verb. cmd_DOTSCRIPT reads
// shell_typed_verb(): "DO" means .prg first, then .dts; anything else,
// including "DOTSCRIPT" and empty (a direct call), means .dts only. "RUN" uses the DO lookup.
// caller_expanded is true when this scope's caller expands the shortcut before
// the dispatcher sees the line. The next dispatch then keeps this word instead
// of recording the expanded token. The dispatcher consumes that mark, so lines
// the running command executes afterwards record their own typed word.
class ShellTypedVerbScope {
public:
    explicit ShellTypedVerbScope(std::string typed_verb, bool caller_expanded = false);
    ~ShellTypedVerbScope();
    ShellTypedVerbScope(const ShellTypedVerbScope&) = delete;
    ShellTypedVerbScope& operator=(const ShellTypedVerbScope&) = delete;
private:
    std::string previous_;
    bool previous_provided_ = false;
};
std::string shell_typed_verb();
bool shell_typed_verb_take_provided();
