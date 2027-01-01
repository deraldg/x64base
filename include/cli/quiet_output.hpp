// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: running a part of a command without showing what it prints
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#pragma once

#include "cli/output_router.hpp"

#include <iostream>
#include <sstream>
#include <streambuf>
#include <string>

namespace cli {

// Drops every line written while it lives: the routed stream (console, capture,
// taps, print/alternate files) and plain std::cout, which some code still writes to
// directly. said() is what came through std::cout.
class QuietOutput {
public:
    QuietOutput()
    {
        OutputRouter::instance().push_mute();
        saved_ = std::cout.rdbuf(&kept_);
    }
    ~QuietOutput()
    {
        std::cout.flush();
        std::cout.rdbuf(saved_);
        OutputRouter::instance().pop_mute();
    }
    QuietOutput(const QuietOutput&) = delete;
    QuietOutput& operator=(const QuietOutput&) = delete;
    std::string said() const { return kept_.str(); }

private:
    std::stringbuf kept_;
    std::streambuf* saved_ = nullptr;
};

} // namespace cli
