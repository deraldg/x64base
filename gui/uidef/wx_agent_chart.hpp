// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the Workbench's Agents menu pieces: the chart dialog and the agent output window
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental
#pragma once

// AIF-204 agent objects, phase A2 step 2 (scoping doc section 5, "GUI / TUI:
// menu Agents"). The Workbench does not draw charts itself: it builds the
// same in-line command a script would type (AGENT MERMAID <alias> BY <field>
// ...), runs it through the Workbench session like any command, and shows
// what the agent wrote. So the GUI, the console and a script give the same
// file from the same numbers, and the SYSAGENTRUN row is the same.
//
// The picture is the PNG the agent asks mermaid-cli for; wxWidgets' own SVG
// reader (NanoSVG) draws no text, so an SVG would show without its labels.
// When no PNG was drawn (mermaid-cli missing, or outside programs off for the
// session) the window shows the agent's one-line reason and the text.

#include <filesystem>
#include <string>
#include <vector>

class wxWindow;
class wxFrame;

namespace uidef::agents {

struct ChartChoices {
    std::vector<std::string> tables;   // open aliases in the current workspace
    std::string table;                 // preselected alias, may be empty
    std::vector<std::string> fields;   // fields of `table` when known, else empty
};

// The dialog: table, kind (pie, bar, line), group-by field, measure. Returns
// the AGENT MERMAID command line, or "" when cancelled.
std::string ask_chart(wxWindow* parent, const ChartChoices& choices);

// The .mmd file the agent reported in its transcript ("... written to X.mmd"),
// as a path under `agents_dir`; empty when the run wrote nothing (a refusal).
std::filesystem::path written_file(const std::string& transcript, const std::filesystem::path& agents_dir);

// Opens a window with the PNG beside the .mmd (when there is one), the
// agent's drawing note, and the full transcript (the SQLSEL, its rows and the
// Mermaid text). Returns the window, or nullptr when it could not be made.
wxFrame* show_output(wxWindow* parent, const std::string& command, const std::string& transcript,
                     const std::filesystem::path& agents_dir);

} // namespace uidef::agents
