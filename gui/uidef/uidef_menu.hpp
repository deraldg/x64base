// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: an app's menu bar read from a table when the app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu.hpp -- the menu bar is a table (GUI app harness, step 1).
//
// Owner go 2026-12-24 PT. One row is one menu item. Change a row, start the app
// again, and the menu has changed; nothing is generated or rebuilt.
//
// Prior art: VFP kept a menu as a table too (.MNX), but generated a program
// from it (.MPR), which then went stale. UIDEF holds menu rows the same way
// (import_mnx.py, uidef_wx.py emit_menu), with the caption inside a memo and
// the C++ made at build time. This reads plain columns at run time, so BROWSE,
// REPLACE or the app's own table form can edit them. The words are UIDEF's:
// parent, ordinal, caption, message, and its capability names (edit.copy).
//
// The columns, the action names and what counts as a wrong row are in
// uidef_menu_rules.hpp, which the checker (uidef_menu_check.cpp) shares.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "uidef_menu_rules.hpp"

class wxFrame;

namespace uidef::data { class Provider; }

namespace uidef::menu {

struct Action {
    std::function<void(const std::string& target)> run;
    // Greyed while this is false (asked whenever the menu opens). Empty = always on.
    std::function<bool()> ready;
    // Why this target can never work ("There is no screen X."); empty = it can.
    std::function<std::string(const std::string& target)> refuse;
};
using Actions = std::map<std::string, Action>;

// What the app says about itself.
struct App {
    std::string name;     // "Cascade Precision Mfg"
    std::string about;    // Help, About
    std::string where;    // Help, About this menu: which table, how to change it
};

// What work.form does, for an app that has work forms (uidef_work.hpp); call it
// before the menu is made. Without it, such a menu row is greyed and says why.
void set_work(std::function<void(const std::string& form)> run, std::function<std::string(const std::string& form)> refuse);
// The same for dot.run, a function of one of the app's Dot programs (uidef_dot.hpp).
void set_dot(std::function<void(const std::string& target)> run, std::function<std::string(const std::string& target)> refuse);

// Do what a menu row with this action and target would, for a button of a
// designed screen. Nothing happens when the app's menu could not do it.
void run(const std::string& action, const std::string& target);

// What each action in actions() does in a wx app.
Actions standard_actions(wxFrame* frame, uidef::data::Provider& data, const App& app);

// Build the menu bar from the rows and put it on the frame. Returns what is
// wrong with the rows, one sentence each: such an item is greyed or left out,
// the rest work. help.menu shows the same list.
std::vector<std::string> install(wxFrame* frame, const std::vector<Row>& rows, const Actions& actions);

} // namespace uidef::menu
