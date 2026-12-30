// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: reading one theme, a row of HOUSE_Themes, for the desktop apps
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental

// gui/uidef/uidef_theme.hpp -- an app's row names its theme (uidef_app.hpp,
// Theme), and the theme is a row of its own: dottalkpp/data/apps/README.md,
// "Themes", explains the columns. The web page reads the same rows by the same
// rules (gui/web/lib/theme.js). No toolkit here; uidef_paint.hpp puts the
// colors on the windows.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace uidef::theme {

struct Theme {
    std::string id, title;             // id empty = no theme: the program's own colors
    int stripe = 1;                    // how many rows wide a stripe is; 0 = none
    // "Paper_Light" -> "#ffffff". All 26 when id is not empty.
    std::map<std::string, std::string> colors;
    std::vector<std::string> problems; // a sentence each
};

// A theme with a part missing or wrong is not used: half of it could put dark
// words on a dark ground. The web page has a full set of its own to fill in
// with; a desktop app has the system's, which is not made for the theme's.
Theme read(const std::string& path, const std::string& id);

// Every theme there: its Theme_ID and its Title, in the table's order.
std::vector<std::pair<std::string, std::string>> all(const std::string& path);

} // namespace uidef::theme
