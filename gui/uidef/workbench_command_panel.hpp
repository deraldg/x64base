// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the TupTalk page's model: a command's forms from DESCRIBE COMMAND, the line they build, the state report as a grid
// project: project.x64base.gui
// lane: self-describing-objects
// owner: member.derald
// status: candidate
#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// DQ-0069 step 3. Nothing here knows a verb of any command: the forms come from
// the usage contract in the HELP store, so a verb added there shows on the page
// after the next CMDHELP BUILD, with no change to this code.
namespace dottalk::workbench {

// The commands the page offers. The reader works for any command; each one is
// added here after someone has read how its usage lines come out (choice P-a).
const std::vector<std::string>& panel_commands();

struct PanelInput {
    std::string label;                  // the blank's name, or the words a switch adds
    std::vector<std::string> choices;   // not empty: pick one
    bool is_switch{};                   // optional words: on or off (any value is on)
    bool required{}, repeats{};
};
struct PanelForm {
    std::string line;                   // the usage line as the contract has it
    bool readable{};
    std::string why_not;
    std::vector<PanelInput> inputs;     // in the order they appear in the line
    nlohmann::ordered_json parts;       // DESCRIBE COMMAND's `parts`
};
struct PanelCommand {
    std::string name, summary, changes, store_built;
    std::string state_report;           // empty: the command reports no state
    std::string warning;                // a declared report the page will not run
    std::vector<std::string> notes;
    std::vector<PanelForm> forms;
    std::string error;
    bool ok() const { return error.empty(); }
};
PanelCommand read_panel_command(const nlohmann::ordered_json& described, const std::string& store_built);

// The command line for one form, one value per input. False with the reason
// when a needed blank is empty or the engine would not read the line as shown.
bool build_command_line(const PanelForm& form, const std::vector<std::string>& values,
                        std::string& line, std::string& why);

// A state report (a describe_v1 list) as columns and rows of text.
struct PanelReport {
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
    std::string note;                   // "3 entries: 1 new, 1 ok, 1 invalid"
    std::string error;
};
PanelReport read_panel_report(const std::string& text);

}
