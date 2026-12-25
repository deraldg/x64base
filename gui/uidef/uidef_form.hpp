// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the default form: a window for any table, built at run time from its DESCRIBE descriptor
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental

// gui/uidef/uidef_form.hpp -- DESCRIBE step D5 for the house renderer (wx).
//
// Owner go 2026-12-24 PT ("yes and yes", then "begin"): any table gets a usable
// screen from its UI descriptors with nobody designing it. UIDEF describes the
// screens somebody designed; this is the screen a table gets when nobody did.
//
// Prior art: VFP's AutoForm wizard and Access's one-click Form make a form from
// a table once, as source that then goes stale; Naked Objects and Django admin
// build it at run time from what the object says about itself. This is the
// second kind (scoping ruling D-j, "read live"): nothing is generated, so a new
// table or a new caption needs no rebuild. In the tree: the shared grid
// (uidef_grid.hpp), the layout rule of DESCRIBE FIT (cli/field_fit.hpp), and
// the data seam (uidef_data.hpp), which is why the same window works over the
// in-process engine and over x64base_sqld.
//
// What it shows: the table's rows in the shared grid, 200 at a time, and under
// them the selected row as a record form: caption, value as the stored format
// shows it, help as the tooltip, hidden fields left out, memos full width at
// the end.
//
// Editing (owner "yes add editing", 2026-12-24 PT) is the designed screens'
// (uidef_grid.hpp edit_wire): a cell, Add row, Delete row, Commit edits, Roll
// back. The record form adds one thing, typing in place: leaving a box stages
// its value through the same two calls. No second write path. Fields the seam
// refuses (the key, a table without one over the server) are greyed, and the
// status bar says why. A form with changes not written asks before it closes.
#pragma once

#include <string>

class wxFrame;
class wxWindow;

namespace uidef::data { class Provider; }

namespace uidef::form {

// Open the default form for one table. It belongs to `parent`'s window and
// closes with it. nullptr and `error` when the table cannot be opened.
wxFrame* open(wxWindow* parent, uidef::data::Provider& data, const std::string& table, std::string& error);

// Let the user pick a table from the provider's list, then open it.
void pick(wxWindow* parent, uidef::data::Provider& data);

// Closing the app's window asks the open forms first, so nothing typed in one
// is lost unasked. install_menu() does this too.
void guard_close(wxFrame* frame);

// Add the Tables menu ("Open a table...", Ctrl+T) to an app's window, for an
// app with no menu table (uidef_menu.hpp).
void install_menu(wxFrame* frame, uidef::data::Provider& data);

} // namespace uidef::form
