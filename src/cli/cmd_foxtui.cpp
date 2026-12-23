// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|FOXTUI
// command: FOXTUI
// category: turbo-vision-ui
// status: supported-conditional
// noargs: interactive-launch
// effect: interactive
// mutates: ui-and-delegated-command-state
// usage-access: FOXTUI USAGE
// summary:
//   Launch the orthogonal FoxPro-style command window when Turbo Vision is linked.
//
// usage:
//   FOXTUI
//   FOXTUI USAGE
//
// examples:
//   FOXTUI
//
// notes:
//   FOXTUI launches the DotTalk command window when Turbo Vision is linked
//   (DOTTALK_TV_AVAILABLE). Enter runs a shell line. Alt-X or File/Exit
//   returns to the caller. ArcticTalk remains ARCTICTALK, FOXTALK, and TVISION.
//   FOXTUI USAGE prints usage.
//   Without Turbo Vision, FOXTUI prints link status only.
//
// risk:
//   mutates_table_data: no
//
// related:
//   TVISION
//   ARCTICTALK
//   FOXTALK
//

#include <iostream>
#include <sstream>
#include <string>
#include <cctype>

#include "xbase.hpp"
#include "cli/shell_exit_request.hpp"
#include "tui/foxpro.hpp"
#include "tv/tv_console_session.hpp"

namespace {

static void print_foxtui_usage()
{
    std::cout
        << "Usage:\n"
        << "  FOXTUI\n"
        << "  FOXTUI USAGE\n"
        << "Notes:\n"
        << "  - With Turbo Vision linked, FOXTUI launches the DotTalk command window.\n"
        << "  - Alt-X or File/Exit returns to the shell.\n"
        << "  - TVISION launches ArcticTalk.\n"
        << "  - Without Turbo Vision, FOXTUI prints link status only.\n";
}

} // namespace

// Signature must match the shell's command registry:
//   void cmd_FOXTUI(xbase::DbArea&, std::istringstream&)
void cmd_FOXTUI(xbase::DbArea& area, std::istringstream& args) {
    std::string tok;
    if (args >> tok) {
        for (char& ch : tok) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }

        if (tok == "USAGE" || tok == "HELP" || tok == "?") {
            print_foxtui_usage();
            return;
        }
    }

#if DOTTALK_TV_AVAILABLE
    // The shell already registered the command surface. run() returns
    // when the user leaves through the menu or Alt-X.
    {
        dottalk::tui::TvConsoleSession console;  // before the app: hands the console back last
        dottalk::tui::TDotTalkApp app(area);
        app.run();
    }
    xbase::clear_shell_exit_request();
#else
    (void)area;
    std::cout
        << "Turbo Vision (TUI) is not linked in this build.\n"
        << "FOXTUI is present so the command resolves.\n"
        << "Rebuild with Turbo Vision enabled to launch the DotTalk command window.\n";
#endif
}
