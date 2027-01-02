// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: what a menu table means and what is wrong with one, with no toolkit in it
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu_rules.hpp -- the menu table's rules, once (GUI app
// harness step 2, owner "yes" 2026-12-24 PT). The app (uidef_menu.cpp, wx) and
// the checker (uidef_menu_check.cpp, no window) both ask plan(), so the checker
// cannot pass a row the app refuses. No wx here: another renderer (the web one
// is planned) can use the same rules.
//
// Columns (character unless said):
//   Menu_ID   number, the row's own key      Parent_ID  number, 0 = on the bar
//   Ordinal   number, order under the parent
//   Caption   "&File"; "&" marks the letter to underline, "&&" is an ampersand,
//             "-" alone is a separator       Shortcut   "Ctrl+O"
//   Action    a name from actions() below    Target     what the action acts on
//   Message   help for the item (the status bar)
// A row other rows name as their parent is a menu; it needs no action.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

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

// A screen: a page of the app's UIDEF document. The id is fixed (its OBJID);
// the path is its tab captions today, "Inventory / Items".
struct Screen { std::string id, path; };

// The screen a target names, by id or, as the first menu tables did, by its
// captions. -1: there is none.
int find_screen(const std::vector<Screen>& screens, const std::string& target);

// Every action a house app has, and what its Target must name.
// Work: a form of the app's table of work forms (uidef_work.hpp).
// Dot: a function of one of the app's Dot programs (uidef_dot.hpp).
enum class Takes { Nothing, Screen, Table, Work, Dot };
const std::map<std::string, Takes>& actions();

// What is wrong with a target for an action the app has; empty = nothing.
// Keyed by action name in lower case; an action that is not there is unknown.
using Known = std::map<std::string, std::function<std::string(const std::string& target)>>;

// A key as the rules compare it: "Ctrl+Shift+O". Empty: not a key.
std::string normal_key(const std::string& shortcut);

struct Item {
    Row row;
    std::string key;            // the shortcut it gets; empty = none
    std::string why;            // it is greyed, because ...; empty = it works
    bool separator = false;
    std::vector<Item> under;    // a menu
};

struct Plan {
    std::vector<Item> bar;
    std::vector<std::string> problems;   // a sentence each; the rest of the menu works
};

Plan plan(const std::vector<Row>& rows, const Known& known);

// Advice on a menu that works: a target that names a screen by its captions, a
// target its action does not use, two items in one menu with one underlined letter.
std::vector<std::string> advice(const std::vector<Row>& rows, const std::vector<Screen>& screens);

} // namespace uidef::menu
