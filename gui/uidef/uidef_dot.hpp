// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: a menu item or button that runs a function of a Dot program
// project: project.x64base.gui
// lane: AIF-224
// owner: member.derald
// status: experimental

// gui/uidef/uidef_dot.hpp -- Dot step 7 (owner 2027-01-01 PT: "dot's next step
// start"), rules DL126 to DL129 of the Dot language reference. An app's own step
// without a form: the action dot.run, in a menu row or on a designed button.
//
// Prior art: a menu choice of FoxPro's menu designer runs a procedure of the app's
// own program; here a work form already runs the app's work.py (uidef_work.hpp).
//
// The target is <program>.<function>, such as students.honor_roll. The program is
// <Folder>/dot/students.prg, always: a row cannot name a file somewhere else. It
// holds functions and classes only. The function's parameters are named like
// fields: each gets that field of the row that is selected in the app.
//
// It runs in a dottalkpp program of its own (UIDEF_ENGINE, which the launcher
// sets), over the app's data copy, and the app lets go of its tables meanwhile,
// as for a work form. What the function prints, and a value it returns, are shown.
#pragma once

#include <functional>
#include <string>
#include <vector>

class wxFrame;

namespace uidef::data { class Provider; }

namespace uidef::dot {

struct Function {
    std::string error;                  // why it cannot be used; empty = it can
    std::string program, name;          // the path of the .prg; the name in its FUNCTION line
    std::vector<std::string> fields;    // its parameters
};
// folder: the app's own folder (HOUSE_Apps, Folder).
Function find(const std::string& folder, const std::string& target);

// A field of a row as Dot writes it. type: the field's letter. Empty: it cannot be.
std::string literal(char type, const std::string& value);

// The program that calls it.
std::string call(const Function& f, const std::vector<std::string>& values);

// What the engine printed, without the lines that are not the function's. For a
// program that stopped: first why, in the words of the error.
struct Answer { bool ok = false; std::string text; };
Answer answer(const std::string& printed);

#ifdef UIDEF_WORK_WINDOW
void run(wxFrame* frame, uidef::data::Provider& data, const std::string& title, const std::string& folder, const std::string& target);
#endif

} // namespace uidef::dot
