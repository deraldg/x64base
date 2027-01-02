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
//                 house_app: its screens are read when it starts: the designed
//                 ones in Screens, or else each made from a table's description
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
//   Screens       the table its designed screens are in, in screens/ of its Folder
//                 (uidef_document.hpp); empty = none. For cascade_app it holds the
//                 rows the program was made from, and the web page (gui/web) draws
//                 them; house_app_check says when the two differ
//   Work          the table of its work forms, in work/ of its Folder, beside the
//                 program that does them, work.py (uidef_work.hpp); empty = none.
//                 For house_app with Screens only
//   First_Action, First_Target  what it opens first, in a menu row's words:
//                 open.screen ITEMS, or open.table STUDENTS
//   Theme         its colors: a row of HOUSE_Themes, the table beside this one, by its
//                 Theme_ID; empty = the program's own. The web page and the
//                 desktop programs read them (gui/web/lib/theme.js, uidef_paint.hpp)
//   Language, Region, Time_Zone  three optional pieces (owner 2027-01-01 PT): the value
//                 is where the app starts, and empty = the app has not got the piece.
//                 auto = from the person's computer or browser; else one such as it,
//                 de-DE and America/Los_Angeles. They are checked here
//                 (uidef_region.hpp, uidef_zone.hpp). A table made before them is still read
//   Words         the table of the app's own words in other languages, in words/ of its
//                 Folder: its title, menu, captions and help, a row for each text and
//                 language. Empty = they stay English. For an app with a Language only
#pragma once

#include <string>
#include <vector>

#include "uidef_menu_rules.hpp"

namespace uidef::app {

struct App {
    std::string id, title, about, program, folder, tables, table_list, keys, indexes, captions, menu,
        screens, work, first_action, first_target, theme,
        language, region, time_zone, words;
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

// Has this app designed screens, so that open.screen can open one?
bool has_screens(const App& app);
// Where the table of its designed screens is; empty when Screens is.
std::string screens_path(const App& app, const std::string& data_root);

// What is wrong with Theme, by the table of themes at path; empty = nothing.
std::string theme_problem(const App& app, const std::string& path);

// What is wrong with Language, Region and Time_Zone, a sentence each.
std::vector<std::string> piece_problems(const App& app);

// Where the table of its work forms is; empty when Work is.
std::string work_path(const App& app, const std::string& data_root);

// The app's own words: a row for each text and language. problems: rows that are left out.
struct Word { std::string english, language, text; };
struct Words {
    std::vector<Word> all;
    std::vector<std::string> problems;
    std::string error;   // why the table cannot be used; empty = it can
};
std::string words_path(const App& app, const std::string& data_root);   // empty when Words is
Words read_words(const std::string& path);
Words plan_words(std::vector<Word> rows);   // the rules alone
// The texts of the app that have no row in some language, and the rows no text uses, a sentence each.
std::vector<std::string> words_missing(const Words& words, const std::vector<std::string>& texts);
std::vector<std::string> words_unused(const Words& words, const std::vector<std::string>& texts);

// The names in Table_List.
std::vector<std::string> table_list(const App& app);

// What is wrong with the row itself, a sentence each. known: as for a menu.
std::vector<std::string> problems(const App& app, const uidef::menu::Known& known);

} // namespace uidef::app
