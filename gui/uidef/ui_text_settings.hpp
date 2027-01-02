// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the one C++ reader/writer of the per-user text size (text_size.json) for every house wx GUI (DQ-0118..DQ-0127)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
// @dottalk.contract X64BASE_UI_TEXT_SETTINGS_V1
// gui/uidef/ui_text_settings.hpp -- one per-user text size for the house GUIs.
//
// Owner 2026-12-19: "can we add fonts, and or a least typeface sizes, its hard
// for me to see the tiny words in the portal launcher" and "add it to our erp
// browser too". The LabTalk Portal (Python Tk) and this app read and write the
// SAME file, and owner 2026-12-19: "that should be central, one source of truth
// for all our apps". The contract is docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md
// (Python reader: labtalk/portal/ui_text_settings.py); this is the one C++
// reader/writer, for every wx app (generated UIDEF frames, the Workbench):
//
//   Windows  %LOCALAPPDATA%\x64base\ui\text_size.json
//   else     $XDG_CONFIG_HOME (or ~/.config)/x64base/ui/text_size.json
//   {"version": 1, "font_size": <points 8..32; missing or <= 0 = system default>,
//    "font_family": "<family or empty = system default>",
//    "fixed_family": "<monospace family or empty>"}
//
// Missing or bad file = system defaults, never an error. A change rewrites the
// whole file atomically (temp file, then replace) and keeps unknown keys.
// Keys: Ctrl+= larger, Ctrl+- smaller (1 point each), Ctrl+0 back to the
// system default (font_size removed, families emptied); also a View menu.
#pragma once

#include <functional>
#include <string>

class wxWindow;
class wxFrame;
class wxListBox;
class wxMenuBar;

namespace uidef_text {

// Before the frame is shown: apply the saved size and family to the frame and
// every window in it, and add the View menu and its keys (menu = false: the
// app's own menu calls step() instead, uidef_menu.cpp).
void install(wxFrame* frame, bool menu = true);

// The place of the View menu, or wxNOT_FOUND: an app's menu table names it in
// English, and the menu made here has it in the person's language.
int view_menu(const wxMenuBar* bar);

// What those menu items do: +1 larger, -1 smaller, 0 the system default.
void step(wxFrame* frame, int by);

// The same for a size that was picked from a list (the Preferences window): the
// size in points, kSmallest to kLargest, or 0 for the system default.
inline constexpr int kSmallest = 8, kLargest = 32;
int size();
void set_size(wxFrame* frame, int points);

// A dialog built later (Add row): the same size and family.
void dress(wxWindow* top);

// A page of an open window whose controls are made now, by make(): the same
// size and family, and on Windows the display's scale, as the rest got when
// the window opened.
void page(wxWindow* page, const std::function<void()>& make);

// A list box whose entries were just (re)filled: its minimum width fits the
// widest entry in the current letters, capped at 40% of the screen (the rest
// scrolls sideways). Also run for every list box when the size changes.
void fit_list(wxListBox* list);

// The rest of the person's look, in the same file (the contract, "The look"):
// theme  a Theme_ID; empty = the one the app names; "none" = the system's colors
// light  "light" or "dark"; empty = what the system has
// lines  lines around every row and column of a list
// selector  "left", "right", "both" or "none": the row selector of every list; empty = as its screen says
// region  a Region_ID of HOUSE_Regions; empty = the app's own. Only an app with a region reads it
// time_zone  a zone's IANA name; empty = the app's own. Only an app with a time zone reads it
// date_format  a name of SET DATE, such as GERMAN; empty = as the region
// language  a code such as de or pt-BR; empty = the app's own. Only an app with a language reads it, when it starts
struct Look { std::string theme, light; bool lines = false; std::string selector, region, date_format, language, time_zone; };
Look read_look();
void keep_look(const Look& look);

}  // namespace uidef_text
