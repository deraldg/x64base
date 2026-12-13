// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// src/cli/cmd_tvision.cpp
// @dottalk.usage v1
// owner: DOT|TVISION
// command: TVISION
// category: turbo-vision-ui
// status: supported-conditional
// noargs: interactive-launch
// effect: interactive
// mutates: ui-and-cursor-state
// usage-access: TVISION USAGE
// summary:
//   Launch ArcticTalk, the main Turbo Vision shell.
//
// usage:
//   TVISION
//   TVISION USAGE
//
// examples:
//   TVISION
//
// notes:
//   TVISION launches ArcticTalk, the same shell as ARCTICTALK and FOXTALK.
//   The orthogonal command window is FOXTUI.
//   TVISION USAGE prints usage and does not open the shell.
//   Without Turbo Vision, TVISION prints link status only.
//
// risk:
//   mutates_table_data: no
//
// related:
//   ARCTICTALK
//   FOXTALK
//   FOXTUI
//

#include <iostream>
#include <sstream>
#include <string>
#include <cctype>

#include "xbase.hpp"

namespace {

static void print_tvision_usage()
{
    std::cout
        << "Usage:\n"
        << "  TVISION\n"
        << "  TVISION USAGE\n"
        << "Notes:\n"
        << "  - TVISION launches ArcticTalk.\n"
        << "  - ARCTICTALK and FOXTALK launch the same shell.\n"
        << "  - FOXTUI is the orthogonal command window.\n";
}

} // namespace

// Signature must match the shell's command registry:
//   void cmd_TVISION(xbase::DbArea&, std::istringstream&)
void cmd_TVISION(xbase::DbArea& area, std::istringstream& args) {
    std::string tok;
    if (args >> tok) {
        for (char& ch : tok) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }

        if (tok == "USAGE" || tok == "HELP" || tok == "?") {
            print_tvision_usage();
            return;
        }
    }

#if DOTTALK_TV_AVAILABLE
    // cmd_FOXTALK lives in the Turbo Vision library. A lean build does not link it.
    void cmd_FOXTALK(xbase::DbArea&, std::istringstream&);
    cmd_FOXTALK(area, args);
#else
    (void)area;
    (void)args;
    std::cout
        << "Turbo Vision (TUI) is not linked in this build.\n"
        << "TVISION is present so the command resolves.\n"
        << "Rebuild with Turbo Vision enabled to launch ArcticTalk.\n";
#endif
}
