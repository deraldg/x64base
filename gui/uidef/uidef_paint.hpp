// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: putting a theme's colors on the windows of a desktop app
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental

// gui/uidef/uidef_paint.hpp -- owner "continue" 2026-12-29 PT: the desktop apps
// read HOUSE_Themes (uidef_theme.hpp). Light or dark follows the desktop. The
// title bar, the menu bar, the headings of a list, the tabs and the selected row
// are drawn by the system and keep its colors. With a high-contrast desktop on
// Windows no theme is used: the person has chosen their colors.
#pragma once

#include "uidef_theme.hpp"

class wxWindow;

namespace uidef::paint {

// Before the first list is filled: the colors of every window from now on.
void use(const uidef::theme::Theme& theme);

// This window and what is in it. Nothing when no theme is in use.
void apply(wxWindow* top);

} // namespace uidef::paint
