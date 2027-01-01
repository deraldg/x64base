// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: reading the lines of the Preferences window, the rows of HOUSE_Prefs, for the desktop apps
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_prefs.hpp -- one row of HOUSE_Prefs is one line of the
// Preferences window: dottalkpp/data/apps/README.md, "Preferences", explains the
// columns. The web page reads the same rows by the same rules
// (gui/web/lib/prefs.js). No toolkit here; uidef_look.hpp draws the window.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "uidef_rows.hpp"

namespace uidef::prefs {

struct Pref {
    std::string id;        // in capitals: TEXT_SIZE, THEME, LIGHT, GRID_LINES, ROW_SELECTOR, LANGUAGE, REGION, DATE_FORMAT
    std::string caption, unset, message;   // unset: the words for "nothing picked"
    std::vector<std::pair<std::string, std::string>> choices;   // value, words; empty for TEXT_SIZE, THEME, LANGUAGE and REGION, whose choices the program has
};

struct Table {
    std::vector<Pref> rows;             // in order, the ones this app shows
    std::vector<std::string> problems;  // a sentence for each row that is left out
    std::string error;                  // why the table cannot be used; empty = it can
};

// pieces: the optional pieces this app has (Language, Region, Time_Zone). A row
// that belongs to a piece the app has not got is left out, which is no problem.
Table read(const std::string& path, const std::vector<std::string>& pieces = {});
Table plan(std::vector<uidef::rows::Row> rows, const std::vector<std::string>& pieces = {});   // the rules alone

} // namespace uidef::prefs
