// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: where each open DotScript block began, and the report of blocks left open at the end of a script
// project: project.x64base.runtime
// lane: AIF-219
// owner: member.derald
// status: supported

// src/cli/unclosed_blocks.hpp -- AIF-219, DotScript 1.0 item E15.
// Spec: docs/maintenance/DOTSCRIPT_ERROR_HANDLING_SPEC_V1.md sec. 2.
//
// The block commands say when a block opens. A script reader says which file
// and line it is running. At the end of the file the reader reports every
// block that it opened and that is still open. Nothing here opens, closes or
// changes a block.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace dottalk::blocks {

enum class Kind { Scan, While, Until, Loop };

// Called by the block commands at the moment a block opens.
void loop_opened(Kind kind);
void if_opened();
void if_closed();

// The file given to --script. Empty when stdin is not a script.
void set_shell_script(const std::string& file);
const std::string& shell_script();

// One per running script. Blocks opened while it is the innermost scope
// belong to it.
class Scope {
public:
    // An empty file makes the scope inert (the interactive prompt).
    explicit Scope(std::string file);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    void at_line(std::size_t line);

    // Reports the blocks of this scope that are still open. held_while and
    // held_until say whether this reader still captures for those two.
    // STOP_ON_ERROR OFF: a warning, and no error state is recorded.
    // Otherwise: an error is recorded and true is returned; the caller then
    // takes its usual stop path. first_line receives the outermost line.
    bool report_open(std::size_t* first_line = nullptr,
                     bool held_while = true, bool held_until = true);

private:
    std::string file_;
    std::uint64_t id_ = 0;
    std::uint64_t outer_id_ = 0;
    std::size_t outer_line_ = 0;
};

} // namespace dottalk::blocks
