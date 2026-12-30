// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: putting a theme's colors on the windows of a desktop app
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental

// gui/uidef/uidef_paint.hpp -- owner "continue" 2026-12-29 PT: the desktop apps
// read HOUSE_Themes (uidef_theme.hpp). Light or dark follows the desktop,
// or the person (uidef_look.hpp). The
// title bar, the menu bar, the headings of a list, the tabs and the selected row
// are drawn by the system and keep its colors. With a high-contrast desktop on
// Windows no theme is used: the person has chosen their colors.
#pragma once

#include "uidef_theme.hpp"

class wxWindow;

namespace uidef::paint {

// Before the first list is filled: the colors of every window from now on. ends:
// "light" or "dark", or empty for what the system has. lines: around every row
// and column of a list.
void use(const uidef::theme::Theme& theme, const std::string& ends = "", bool lines = false);

// Is a theme in use? Not with a high-contrast desktop, whatever was asked for.
bool on();

// This window and what is in it.
void apply(wxWindow* top);

// Every open window, after another use().
void apply_all();

} // namespace uidef::paint
