// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the boxes of a form tied to one record: showing it, typing in place, and a designed form's own record
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_record.hpp -- text boxes over a record (GUI app harness step
// 4, owner "yes" 2026-12-24 PT). Two parts:
//
//   Boxes   what a box does while a record is shown in it. This was inside the
//           default form (uidef_form.cpp); both kinds of form now use it, so a
//           value is typed, staged, refused and put back in one way.
//   Form    a designed form's record: a UIDEF document whose text boxes and
//           check boxes name a field in BINDING, such as an imported FoxPro
//           form. uidef_wx.py writes the calls.
//
// Prior art: FoxPro binds a control to alias.field (ControlSource) and its form
// wizard adds a row of buttons (Top, Prev, Next, Bottom, Add, Delete ...); Access
// has the same as record navigation buttons. Those buttons come from a class
// library that is not on our machines, so Form draws its own in their place.
//
// Rules, as in uidef_grid.hpp: data only through uidef::data::Provider and
// Cursor, and never uidef::data::provider(). Nothing is written until Commit
// edits, except a new row, which is written when it is saved: its key is made then.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <wx/string.h>

#include "uidef_data.hpp"
#include "uidef_grid.hpp"

class wxCheckBox;
class wxFrame;
class wxPanel;
class wxTextCtrl;
class wxTopLevelWindow;
class wxWindow;

namespace uidef::record {

class Boxes {
public:
    // What the boxes ask of the form around them.
    struct Owner {
        std::function<std::uint64_t()> record;           // the record shown now; 0 = none
        std::function<void()> reread;                    // something was staged or dropped: read, then show()
        std::function<bool(std::uint64_t)> bring_back;   // show this record again; false: it is not there
        std::function<wxString()> where;                 // starts the status line: the table, the record
    };
    Boxes(wxTopLevelWindow* window, uidef::data::Provider& data, int slot, std::string title,
          std::vector<cli::fielddisp::FieldDescription> fields, Owner owner);

    // locked: the form itself says it is only to look at.
    void add(const std::string& field, wxTextCtrl* box, bool locked = false);
    void add(const std::string& field, wxCheckBox* box, bool locked = false);
    bool empty() const { return boxes_.empty(); }

    // Put a record's values in the boxes and mark which can be typed in.
    void show(const std::vector<uidef::grid::ShownField>& values);

    bool typed() const;        // a value is being typed and is not staged yet
    // Finish with the box being edited. False when its value was refused: the
    // reason was shown, and the value is back in its box to be corrected.
    bool settle();
    // True when the window can go: nothing is staged here, or the user said
    // what to do with it.
    bool may_close();
    void say(const std::string& what);
    bool busy() const { return busy_ > 0; }   // a message is on screen
    void focus_first();        // the first box that can be typed in

    // A new row: the boxes go blank, those of its fields can be typed in, and
    // nothing is staged. show() ends it.
    void begin_new(const uidef::data::NewRow& row);
    std::vector<std::pair<std::string, std::string>> new_values() const;

    // While one lives, a change of focus is ours, not the user moving on.
    struct Busy {
        explicit Busy(Boxes& b) : boxes(b) { ++boxes.busy_; }
        ~Busy() { --boxes.busy_; }
        Busy(const Busy&) = delete;
        Busy& operator=(const Busy&) = delete;
        Boxes& boxes;
    };

private:
    struct Box {
        std::string field;
        wxTextCtrl* text = nullptr;
        wxCheckBox* check = nullptr;
        bool locked = false;
        wxString shown;        // what it shows when it is not being edited
    };
    wxWindow* window_of(const Box& b) const;
    std::string caption(const std::string& field) const;
    char type_of(const std::string& field) const;
    void enter(Box& b);
    void clicked(Box& b);
    void allow(Box& b, bool can);
    void mark_editable();

    wxTopLevelWindow* window_;
    uidef::data::Provider& data_;
    int slot_;
    std::string title_;
    std::vector<cli::fielddisp::FieldDescription> fields_;
    Owner owner_;
    std::vector<std::unique_ptr<Box>> boxes_;
    Box* now_ = nullptr;                      // the box being edited, and the cell as read
    uidef::data::EditField edit_;
    wxString loaded_;                         // what the box held when editing began
    bool new_ = false;
    int busy_ = 0;
};

// ---- a designed form's record ----------------------------------------------

class Form;

// For the document's own window. spec, slot and anchor are a cursor's
// (uidef_data.hpp); edit false makes the boxes read-only.
Form& form(wxFrame* frame, uidef::data::Provider& data, const std::string& spec, int slot,
           const std::string& anchor, bool edit);
void box(Form& f, wxTextCtrl* control, const std::string& field, bool locked = false);
void box(Form& f, wxCheckBox* control, const std::string& field, bool locked = false);
// The record buttons, filled into a panel the document has for them, or made
// as a new panel in `parent`.
void buttons_in(Form& f, wxPanel* panel);
wxPanel* buttons(Form& f, wxWindow* parent);
// After the text size is applied, before the window shows: give a form drawn
// at fixed positions room for its letters, and show the first record.
// body: the window the document's controls are in.
void start(Form& f, wxWindow* body);

// What a menu does to the record of a designed form (uidef_menu.cpp), as
// uidef::grid::act does to a list. can_act: this window has such a record, and
// for Commit and RollBack something to write or drop.
bool can_act(wxWindow* top);
bool can_act(wxWindow* top, uidef::grid::Do what);
void act(wxWindow* top, uidef::grid::Do what);

// The record on screen in every form, read again: dates and numbers are written
// in another way now (uidef::grid::set_style).
void read_all_again();

// Drop every form's cursor; before the provider shuts down.
void clear();

} // namespace uidef::record
