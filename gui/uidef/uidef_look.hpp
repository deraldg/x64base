// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the look a person picks in a desktop app: theme, light or dark, grid lines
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

class wxFrame;

namespace uidef::look {

// When the app starts, before a list is filled. path: the table of themes; own:
// the theme the app's row names.
void start(const std::string& path, const std::string& own);

// Adds Colors to the frame's View menu. The program adds it, not the menu
// table: a data copy keeps the menu table it was made with.
void menu(wxFrame* frame);

} // namespace uidef::look
