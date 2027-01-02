// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the look a person picks in a desktop app: theme, light or dark, grid lines, and the Preferences window
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental

// gui/uidef/uidef_look.hpp -- owner "continue" 2026-12-29 PT: each person picks
// their look. View, Colors has the themes of HOUSE_Themes, light or dark, and
// grid lines. The choice is kept in the file with the text size
// (ui_text_settings.hpp), so it holds for every house app the person starts.
#pragma once

#include <string>
#include <vector>

class wxDialog;
class wxFrame;

namespace uidef::look {

// When the app starts, before a list is filled. path: the table of themes; own:
// the theme the app's row names.
void start(const std::string& path, const std::string& own);

// Adds Colors to the frame's View menu. The program adds it, not the menu
// table: a data copy keeps the menu table it was made with.
void menu(wxFrame* frame);

// The Preferences window (owner 2027-01-01 PT: "we need a prefs menu object
// anyway"): a line for each row of HOUSE_Prefs (uidef_prefs.hpp). It changes
// the same settings as the Colors menu and the text size keys, at once. The
// action edit.preferences opens it, so an app has it when its menu table asks.
// path: the table; pieces: the optional pieces the app has.
void preferences_from(const std::string& path, std::vector<std::string> pieces);

// The app has a region (the column Region of its row): its lists and forms write
// dates and numbers as that region, or the person's own choice, says. path: the
// table of regions; own: the row's value. Before a list is filled.
void regions_from(const std::string& path, const std::string& own);

// The app has a time zone (the column Time_Zone of its row): a T field that holds a
// moment reads in the zone the person picked, or the row's, "auto" being this
// computer's (uidef_zone.hpp). Before a list is filled.
void zone_from(const std::string& own);

// The app has a language (the column Language of its row): its windows speak the
// person's choice, or what the row says, "auto" being this computer's language.
// Before any window is made.
void language_from(const std::string& own);

std::string no_preferences();           // why there is no window; empty = there is
void preferences(wxFrame* frame);       // shows it until it is closed
wxDialog* preferences_window(wxFrame* frame);   // the window itself, each list named by its Pref_ID

} // namespace uidef::look
