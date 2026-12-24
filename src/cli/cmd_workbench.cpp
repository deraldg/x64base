// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: candidate

// src/cli/cmd_workbench.cpp
// -----------------------------------------------------------------------------
// WORKBENCH -- launch the house GUI, the generated ArcticTalk Workbench.
//
// Owner rulings, 2026-12-15: "I accept the recommendation to make arctictalk
// workbench our house gui", "freeze app_gui as alpha/exp", and (card) a new
// WORKBENCH command opens the house GUI while APPGUI / GUI stay frozen on the
// older dottalk_wb. The Workbench is gui/uidef (layout authored as a UIDEF DBF,
// compiled to wx/C++, one engine on one worker using the prompt's own command
// executor). See gui/uidef/WORKBENCH.md.
//
// It is a SEPARATE EXECUTABLE with the engine compiled in, so this command
// checks the build stamp beside it (include/cli/gui_launch.hpp) and refuses a
// copy built from another commit instead of opening today's data with older
// table code. WORKBENCH STALE launches it anyway, with a warning.
//
// The Workbench is started on THIS session's DATA root (--data-root), so the
// window and the prompt look at the same files even after SETPATH.
// -----------------------------------------------------------------------------

// @dottalk.usage v1
// owner: DOT|WORKBENCH
// command: WORKBENCH
// category: gui
// status: candidate
// noargs: launch
// effect: launch-ui-or-report
// mutates: none
// usage-access: WORKBENCH USAGE
// summary:
//   Launch the house GUI -- the ArcticTalk Workbench (arctictalk_workbench) --
//   as a separate process on this session's DATA root, after checking it was
//   built from the same commit as this CLI; or report by name why not.
//
// usage:
//   WORKBENCH
//   WORKBENCH STALE
//   WORKBENCH USAGE
//
// examples:
//   WORKBENCH
//   WORKBENCH USAGE
//
// notes:
//   Authorized by identity permission `app.gui`, the same permission as APPGUI
//   (resource class "app", not "host"). The owner is exempt.
//   The executable's declared home is the GUI path slot (SETPATH GUI), which the
//   build fills: build.ps1 and the pro-md preset build and stage it by default.
//   A missing or different arctictalk_workbench.stamp is refused, naming both
//   identities (version|commit|dirty) and the rebuild command. WORKBENCH STALE
//   launches anyway. APPGUI / GUI still launch the frozen dottalk_wb.
//
// risk:
//   launches_external_process: yes -- one first-party executable, quoted arguments
//   reads_files: yes -- probes for the executable and reads its stamp
//   mutates_data: no
//   mutates_session: no
//   writes_files: no
//
// related:
//   APPGUI
//   DESCRIBE
//   WORKSPACE

// @dottalk.location v1
// id: DOTSRC-DOTTALKPP-CLI-CMD-WORKBENCH
// home: src/cli
// canonical-path: src/cli/cmd_workbench.cpp
// project: dottalkpp
// role: command-implementation
// @dottalk.end

#include "cli/command_output.hpp"
#include "cli/gui_launch.hpp"
#include "common/path_state.hpp"
#include "dottalk/build_stamp.hpp"
#include "identity/identity_admin.hpp"
#include "shell_commands.hpp"
#include "textio.hpp"
#include "xbase.hpp"

#include <sstream>
#include <string>
#include <vector>

namespace {

const char* const kWorkbenchStem = "arctictalk_workbench";

void print_usage()
{
    cli::cmdout::print_line("WORKBENCH -- launch the house GUI (ArcticTalk Workbench)");
    cli::cmdout::print_line("  WORKBENCH         launch on this session's DATA root, or report why not");
    cli::cmdout::print_line("  WORKBENCH STALE   launch even if it was built from another commit");
    cli::cmdout::print_line("  WORKBENCH USAGE   this text");
    cli::cmdout::print_line(
        "  Authorized by identity permission 'app.gui'. Built and staged by "
        "build.ps1 -WithWorkbench / the pro-md preset. APPGUI launches the frozen dottalk_wb.");
}

} // namespace

void cmd_WORKBENCH(DbArea& /*area*/, std::istringstream& iss)
{
    std::string tok;
    iss >> tok;
    tok = textio::up(tok);

    if (tok == "USAGE" || tok == "HELP" || tok == "?") {
        print_usage();
        return;
    }

    bool allow_stale = false;
    if (tok == "STALE") {
        allow_stale = true;
        tok.clear();
        iss >> tok;
    }
    if (!tok.empty()) {
        cli::cmdout::print_line("WORKBENCH: unexpected '" + tok +
                                "' -- type WORKBENCH USAGE.");
        return;
    }

    {
        const dottalk::identity::Decision d =
            dottalk::identity::agent_permitted("app.gui");
        if (!d.allowed()) {
            cli::cmdout::print_line(
                "WORKBENCH: refused for " + dottalk::identity::acting_member_key() +
                " -- " + d.reason);
            return;
        }
    }

    const auto probes = cli::guilaunch::candidates({kWorkbenchStem});
    const auto exe = cli::guilaunch::first_existing(probes);
    if (exe.empty()) {
        cli::cmdout::print_line("WORKBENCH: the house GUI is not present in this build.");
        cli::cmdout::print_line(
            "WORKBENCH: .\\build.ps1 -WithWorkbench builds and stages it; "
            "CMake option DOTTALK_BUILD_UIDEF_WORKBENCH.");
        for (const auto& p : probes) {
            cli::cmdout::print_line("WORKBENCH:   looked for " + p.path.string() +
                                    "   [" + p.why + "]");
        }
        return;
    }

    const std::string mine = dottalk::build_identity();
    const std::string theirs_raw = cli::guilaunch::stamp_identity(exe);
    if (theirs_raw != mine) {
        const std::string theirs =
            theirs_raw.empty() ? std::string("no stamp") : theirs_raw;
        if (!allow_stale) {
            cli::cmdout::print_line("WORKBENCH: refused -- the Workbench is not from this build.");
            cli::cmdout::print_line("WORKBENCH:   file      " + exe.string());
            cli::cmdout::print_line("WORKBENCH:   built as  " + theirs);
            cli::cmdout::print_line("WORKBENCH:   this CLI  " + mine +
                                    "   [version|commit|dirty]");
            cli::cmdout::print_line(
                "WORKBENCH: rebuild with .\\build.ps1 -WithWorkbench, or type WORKBENCH STALE "
                "to launch it anyway.");
            return;
        }
        cli::cmdout::print_line("WORKBENCH: WARNING launching a Workbench built as " +
                                theirs + ", not " + mine + " (WORKBENCH STALE).");
    }

    std::vector<std::string> args;
    const auto data = dottalk::paths::get_slot(dottalk::paths::Slot::DATA);
    if (!data.empty()) {
        args = {"--data-root", data.string()};
    }
    cli::cmdout::print_line("WORKBENCH: launching " + exe.string() +
                            (data.empty() ? std::string() : " on " + data.string()));
    cli::guilaunch::launch_detached(exe, args);
}
