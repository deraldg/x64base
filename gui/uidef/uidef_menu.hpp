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
// Columns (character unless said):
//   Menu_ID   number, the row's own key      Parent_ID  number, 0 = on the bar
//   Ordinal   number, order under the parent
//   Caption   "&File"; "-" is a separator    Shortcut   "Ctrl+O"
//   Action    a name from Actions below      Target     what the action acts on
//   Message   shown in the status bar
// A row other rows name as their parent is a menu; it needs no action.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

class wxFrame;

namespace uidef::data { class Provider; }

namespace uidef::menu {

struct Row {
    long id = 0, parent = 0, ordinal = 0;
    std::string caption, shortcut, action, target, message;
};

struct Table {
    std::vector<Row> rows;   // deleted records left out
    std::string error;       // why the table cannot be used; empty = it can
};

// Read a menu table by path. Opens the file read-only and closes it again, so
// it works with no engine in the process (client mode).
Table read(const std::string& path);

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

// The actions every house app has: file.open_table, file.exit, edit.cut, copy,
// paste, select_all, row.edit, row.add, row.delete, row.commit, row.rollback,
// view.text_larger, text_smaller, text_normal, open.screen, open.table,
// help.about, help.menu.
Actions standard_actions(wxFrame* frame, uidef::data::Provider& data, const App& app);

// Build the menu bar from the rows and put it on the frame. Returns what is
// wrong with the rows, one sentence each: such an item is greyed or left out,
// the rest work. help.menu shows the same list.
std::vector<std::string> install(wxFrame* frame, const std::vector<Row>& rows, const Actions& actions);

} // namespace uidef::menu
