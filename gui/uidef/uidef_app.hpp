// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: what a row of the table of apps means and what is wrong with one
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_app.hpp -- a whole app is one row (GUI app harness step 3,
// owner "yes" 2026-12-24 PT). The row names the app, its database, its first
// screen and its menu. An app whose screens are all made from its tables'
// descriptions needs no C++ of its own: house_app runs its row.
//
// Prior art: VFP's project file (.PJX) names a main file, but you build an EXE
// from it; Access keeps a database's title, first form and menu bar as startup
// properties read when it opens. This is the second kind, in a table.
//
// The table is HOUSE_Apps (dottalkpp/data/apps). Folders are inside the data
// root (dottalkpp/data) and use "/". Columns, all character:
//   App_ID        the name the launcher takes, such as students
//   Title         the window's title        About     a line for Help, About
//   Program       cascade_app, sap_app: its designed screens are compiled into it
//                 foxpro_app: its window is the FoxPro form STUDENTS.SCX, imported
//                 house_app: every screen is made from a table's description
//   Folder        the app's own folder: its menu (menu/) and its data copy (data/)
//   Tables        the folder its tables are copied from
//   Table_List    which of them, with blanks between; empty = all
//   Keys          their primary keys, such as "STUDENTS.SID TEACHERS.TID", stamped
//                 on the copy when it is made; empty = the tables say themselves.
//                 A row can be added only to a table with a numeric key
//   Indexes       the folder of their .cdx files; empty = none
//   Captions      the folder of their DESCRIBE captions (*.display.json), used
//                 when the database has no display catalog; empty = none
//   Menu          the menu table's name (uidef_menu_rules.hpp)
//   First_Action, First_Target  what it opens first, in a menu row's words:
//                 open.screen ITEMS, or open.table STUDENTS
#pragma once

#include <string>
#include <vector>

#include "uidef_menu_rules.hpp"

namespace uidef::app {

struct App {
    std::string id, title, about, program, folder, tables, table_list, keys, indexes, captions, menu,
        first_action, first_target;
};

struct Apps {
    std::vector<App> all;
    std::string error;   // why the table cannot be used; empty = it can
};
Apps read(const std::string& path);

// The app with this id (any case), or nullptr.
const App* find(const Apps& apps, const std::string& id);

// The columns by their own names, in table order, for a launcher to read.
std::vector<std::pair<std::string, std::string>> columns(const App& app);

// Has this program designed screens, so that open.screen can open one?
bool has_screens(const std::string& program);

// The names in Table_List.
std::vector<std::string> table_list(const App& app);

// What is wrong with the row itself, a sentence each. known: as for a menu.
std::vector<std::string> problems(const App& app, const uidef::menu::Known& known);

} // namespace uidef::app
