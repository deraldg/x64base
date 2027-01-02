// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the shared data-grid runtime for wx house apps (fill, drill, status, edit)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_grid.hpp -- one grid behaviour for every wx house app.
//
// Until DQ-0128 this code was text inside uidef_wx.py, emitted into each
// generated .cpp, so only generated frames could use it. The Workbench shared-
// grids plan (/mnt/project-files/gui-workbench/WORKBENCH_SHARED_GRIDS_PLAN_V1.md,
// gap G1, owner "go" 2026-12-19, ruling W3) moves it here so hand-written code
// (the Workbench Table page) and generated code (the Cascade app) fill, drill,
// follow the status bar and edit the same way, and a fix lands once.
//
// Rules this file keeps:
// - It reaches data ONLY through uidef::data::Provider and Cursor
//   (uidef_data.hpp). No engine header, no shell_engine(): the provider may be
//   in-process, a server client, or the Workbench's worker-thread session.
// - It never calls uidef::data::provider(). Every grid is given its provider
//   when it is filled or bound, so one app can hold grids over any provider.
// - DESCRIBE is read on every fill (one call per work area per fill), so a
//   grid rebound to another area shows the new table's captions and widths
//   (R146: a grid's structure is bound to the AREA).
//
// Two ways to use it:
// - Generated frames own their cursors (uidef_wx.py g_streams) and call
//   fill / bind_status / add_drill / status_follow / edit_wire / fill_start.
// - Hand-written code can hand a cursor over with bind(), and later rebind()
//   the same list control to another cursor when the user picks another table.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include <wx/colour.h>

#include "cli/picture.hpp"
#include "uidef_data.hpp"

class wxBookCtrlBase;
class wxButton;
class wxFrame;
class wxListCtrl;
class wxSizer;
class wxWindow;

namespace uidef::grid {

using uidef::data::Cursor;
using uidef::data::Provider;

// What the grid needs from the app around it. title heads the message boxes
// (edit refused, row added); dress applies the house text size to a dialog
// (wx_host.cpp uidef_host_dress; the Workbench passes uidef_text::dress).
struct Host {
    std::string title = "Cascade";
    void (*dress)(wxWindow*) = nullptr;
    // Makes what is on a page after the window opened, by calling the function
    // it is given, and brings it to the window's text size (wx_host.cpp
    // uidef_host_page). None: the function is called as it is.
    void (*page)(wxWindow* page, const std::function<void()>& make) = nullptr;
};
void set_host(const Host& host);

// Shown and on the current page of every notebook above it. Window flags only,
// so it is true as soon as Show() returns.
bool visible(wxWindow* w);
// True when grid is on the page the user sees below page: every notebook
// between them has the grid's branch as its current page.
bool on_current_page(wxWindow* grid, wxWindow* page);

// The only place rows enter a grid: at most max_rows rows from the top of the
// cursor, columns reconciled on the first row (arity from the row, labels,
// formats, alignment and widths from DESCRIBE). A grid not on screen is
// remembered and read when it shows (fill_pending / fill_if_pending).
void fill(wxListCtrl* grid, Cursor& cursor, std::size_t max_rows, Provider& data);

// The house's row colors (owner 2026-12-24 PT: the two shades were "very faded
// and hard to differentiate"; alternate them row by row). fill() paints every
// row it adds; a list that adds its own rows calls paint_row() after each one.
// Every second row gets band_colour(), and the selected row of a single-select
// list is bold: Windows draws a selection in a pale blue, and in grey when the
// list has not the focus, so color alone does not say which row it is.
// band_colour() is a green, as on ledger paper, to stay clear of both.
// locked_colour() is the ground of a box that cannot be typed in.
// Both follow a dark desktop.
// An app with a theme (uidef_paint.hpp) gives its own with set_look(), before the
// first list is filled: then a stripe is Look::stripe rows wide, 0 for none.
// paper_colour() is the ground of a list and of a box to type in; soft_colour()
// is for the quieter words.
struct Look { bool on = false; int stripe = 1; wxColour paper, band, locked, soft, ground; };
void set_look(const Look& look);
bool dark_desktop();
wxColour band_colour();
wxColour locked_colour();
wxColour paper_colour();
wxColour soft_colour();
wxColour ground_colour();   // around the lists
int stripe();
void paint_row(wxListCtrl* grid, long row);
// Every row again, after the colors changed while the list was open.
void repaint(wxListCtrl* grid);

// Read every remembered grid that is now on screen. from_tab: a tab change,
// where an edit grid re-reads itself (edit_wire).
void fill_pending(bool from_tab);
// One remembered grid, if it is one. True when it was read.
bool fill_if_pending(wxListCtrl* grid);
// After the window is shown: read what is on screen, and from then on read a
// remembered grid when a tab change shows it.
void fill_start(wxWindow* top);
// A page whose lists are made the first time it is shown. A window with many
// tabs spent its start making lists nobody had asked for (measured on Grimwood
// 2026-12-25: the pseudo-SAP app, 78 lists, 7 to 10 s, three quarters of it
// making controls). make() fills the page; the page itself, its name and its
// tab are there from the start, so a menu finds it.
void later(wxWindow* page, std::function<void()> make);
// Make the pages the user would see now in this window (every notebook between
// has them as its current page). Call it before the window is shown, after the
// last later(); fill_start makes the others as their tabs are shown. True when
// a page was made.
bool make_shown(wxWindow* top);
// Make every page of this window that is still to be made: to look for
// something that may be on one of them. True when there was one.
bool make_all(wxWindow* top);

// A grid of rows worked out from other tables (a report: Provider::view) has no
// edit of its own to follow. It is read again each time a tab change shows it,
// and when its window becomes the active one (a table was changed in another),
// unless its cursor says that nothing it reads has changed (Cursor::since_read).
// Before fill_start.
void reread_on_show(wxListCtrl* grid);

// This list's columns are as wide as what is in them, up to 48 characters
// (the screen property Fit). Say it before the first fill().
void fit_columns(wxListCtrl* grid);

// While a program of the app changes the tables (uidef_work.cpp), no list is
// read: hold(true) before Provider::step_aside(), hold(false) after come_back().
// read_all_again() then reads what is on screen, with the same row selected, and
// what is not when it is shown.
void hold(bool on);
void read_all_again();
// A field of the row selected on screen in this window: of the list with the
// focus, else of the first list that has such a field. False: there is none.
// type: the field's letter, for a caller that asks.
bool selected_field(wxWindow* top, const std::string& field, std::string& value, char* type = nullptr);
// The list on screen (the one with the focus, else the first) as a web page to
// print or keep, headed with its tab; empty when it has no rows. The cells as
// shown, hidden fields left out.
std::string list_page(wxWindow* top, const std::string& title, const std::string& foot);

// Contract 4b(c): the status bar shows the grid the user is on. bind_status
// registers a grid as one the status bar can follow; slot < 0 never reports.
void bind_status(wxListCtrl* grid, Cursor& cursor, int slot);
// One SOURCE relation as master and detail: clicking a parent row refills the
// child with the rows whose `on` field equals the parent row's.
void add_drill(wxListCtrl* parent, wxListCtrl* child, Cursor& parent_cursor,
               Cursor& child_cursor, const std::string& on, int rows);
// Wire row clicks (status + drill), tab changes (status) and first-row
// selection for every grid registered so far, and for those of a later() page
// when it is made.
void status_follow(wxFrame* frame);

// Staged editing on one grid: double-click or F2 edits a cell, Delete stages
// removing the row, the four buttons commit, roll back, add and delete.
void edit_wire(wxListCtrl* grid, Cursor& cursor, int slot, int rows,
               wxButton* commit, wxButton* rollback, wxButton* add, wxButton* del,
               Provider& data);
// The same, with its hint and its four buttons made here, for a designed
// screen: the row goes under the grid.
wxSizer* edit_row(wxListCtrl* grid, Cursor& cursor, int slot, int rows, wxWindow* parent, Provider& data);

// Called after every time an edit, Commit, Roll back, Add or Delete on this
// grid has read it again (after edit_wire): what stands beside the grid follows.
// typed: a value beside the grid is being typed and is not staged yet, which
// Commit edits and Roll back must then stay ready for.
void on_edited(wxListCtrl* grid, std::function<void()> changed, std::function<bool()> typed = {});

// What a menu does to the list the user is in (uidef_menu.cpp): the same work
// as the buttons edit_wire was given. The list is the one with the focus, or
// the only editable one on screen in this window; act() says so when neither
// is clear. can_act: there is an editable list on screen, and for Commit and
// RollBack one of them has something to write or drop (owner 2026-12-25 PT).
enum class Do { Edit, Add, Delete, Commit, RollBack };
bool can_act(wxWindow* top);
bool can_act(wxWindow* top, Do what);
void act(wxWindow* top, Do what);
// Copy the selected row as shown, a tab between fields, to the clipboard.
bool can_copy(wxWindow* top);
void copy_row(wxWindow* top);

// Per-grid view options (DQ-0134, Workbench shared grids phase 2). All off by
// default, so a generated grid looks as it always did.
// - record_column: a leading "Record" column with the record number.
// - state_column: a leading "State" column: Deleted, Delete pending (a staged
//   delete) or Buffered (a staged edit), from Cursor::states(); "Current" on
//   the table's current record's row; blank otherwise.
// - keep_current: after every fill, select the row of the table's current
//   record (Cursor::current_record(), read before the page is read).
struct Options {
    bool record_column = false;
    bool state_column = false;
    bool keep_current = false;
    // Keep each row's shown text for record_text() (a record form beside the
    // grid). The list control itself cuts long text on some platforms.
    bool keep_text = false;
};
// Set a grid's options; its columns are rebuilt and it is read again.
void set_options(wxListCtrl* grid, const Options& options);

// One row as the grid shows it, field by field in column order (formatted,
// hidden fields included): what a record form displays, without reading the
// row again or moving the table. Empty unless Options::keep_text is on.
struct ShownField { std::string field, text; };
std::vector<ShownField> record_text(wxListCtrl* grid, long row);

// A value as a grid cell shows it: trimmed, in the field's stored format; a
// date without one as set_style() says.
// d: the field's description, or null for the value as it is.
std::string shown_text(const cli::fielddisp::FieldDescription* d, const std::string& raw);
// How dates and numbers are written in every list and form (an app with a region,
// uidef_region.hpp); YYYY-MM-DD and 1,234.56 until this is called. Reads the lists
// on screen again. What is stored, and what a person types, does not change.
void set_style(const cli::picture::Style& style);
// How a T field that holds a moment reads (an app with a time zone, uidef_zone.hpp):
// false = it is none, and the field reads as always. Reads the lists again.
using Moment = std::function<bool(const std::string& stored, const std::string& picture, const cli::picture::Style& style, std::string& text)>;
void set_moment(Moment moment);
// How many characters that takes at most.
int shown_width(const cli::fielddisp::FieldDescription& d);

// Why a field cannot be typed in, short enough for a status bar when it is the
// key: the field by its caption, not the engine's words.
std::string why_locked(const cli::fielddisp::FieldDescription* d, const uidef::data::EditField& field);

// Paging (DQ-0134): read the grid again from row skip+1 (rows counted after
// its filter and SET DELETED). The offset stays with the grid until the next
// page_to or rebind (which starts at 0). Returns the rows shown.
long page_to(wxListCtrl* grid, std::size_t skip);
std::size_t skip_of(wxListCtrl* grid);

// Run-time binding (plan gap G2). bind() hands the grid its cursor (the grid
// owns it from then on), registers it for the status bar, and fills it.
// rebind() points the same grid at another cursor: the old cursor is dropped,
// every registration (status, drill, edit, pending read) follows the new one,
// the columns are cleared and DESCRIBE is read again for the new area. A grid
// that was never bound is bound. Both return the grid's cursor.
Cursor& bind(wxListCtrl* grid, std::unique_ptr<Cursor> cursor, std::size_t max_rows,
             Provider& data, const Options& options = {});
Cursor& rebind(wxListCtrl* grid, std::unique_ptr<Cursor> cursor);

// Forget one grid (it is being destroyed), or every grid. clear() drops the
// cursors bind() was given; call it before the provider shuts down, since a
// cursor holds engine state.
void forget(wxListCtrl* grid);
void clear();

} // namespace uidef::grid
