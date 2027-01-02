// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the shared data-grid runtime for wx house apps (fill, drill, status, edit)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_grid.cpp -- see uidef_grid.hpp. Lifted from the text that
// uidef_wx.py emitted into every generated .cpp (DQ-0128); the behaviour and
// the reasons for it are unchanged, and the comments that carried those
// reasons came along.
#include "uidef_grid.hpp"
#include "uidef_paper.hpp"
#include "uidef_date_text.hpp"
#include "uidef_words_wx.hpp"

#include <wx/wx.h>
#include <wx/bookctrl.h>
#include <wx/choicdlg.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dialog.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/wrapsizer.h>
#include <wx/wupdlock.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "cli/field_display.hpp"
#include "cli/field_fit.hpp"
#include "cli/picture.hpp"

namespace uidef::grid {
using uidef::words::tr;
using uidef::words::trw;
namespace {

Host g_host;

// Which provider each grid reads through (set by fill, bind and edit_wire).
std::map<wxListCtrl*, Provider*> g_data;
// Which engine column each grid column shows (from the first row).
std::map<wxListCtrl*, std::vector<dottalk::TupleColumn>> g_grid_cols;

// Start-up (owner 2026-12-17: "about a 20 second start time on the app";
// Grimwood: 165 SELECTs + 156 META in 17 s, every grid of every tab read
// before the window showed). A grid is read when it is ON SCREEN: one that is
// not (window not shown yet, a tab not current) is remembered with its cursor
// and read when a tab change shows it. The cursor keeps its filter, so a
// drill-down aimed at a hidden child is read with the latest parent row when
// the child appears.
struct Pending { Cursor* stream; std::size_t rows; };
std::map<wxListCtrl*, Pending> g_pending;
std::set<wxListCtrl*> g_self_refill;            // edit grids re-read themselves
std::set<wxListCtrl*> g_live;                   // reread_on_show
std::function<void(wxListCtrl*)> g_on_filled;   // drill-down: pick row 1
std::function<void()> g_after_fill;             // status bar: the grid on screen
std::function<wxListCtrl*(wxListCtrl*)> g_drill_parent;   // a child's master, or null

// Contract 4b(c): the statusbar renders ONE stream's status_line(). With
// several bound grids the one source is the grid the user is on -- the
// visible page's grid, or the grid last clicked -- as an Access or VFP status
// bar follows the active control (owner go, 2026-12-16). A row click moves
// that table's record pointer to the row; nothing is written.
struct Bound {
    wxListCtrl* grid;
    Cursor* stream;
    int slot;
};
std::vector<Bound> g_bound;

// One SOURCE relation shown as master and detail on one page: the child grid
// is refilled with the rows whose ON field equals the clicked parent row's (a
// FOR filter on the child's own stream).
struct Drill {
    wxListCtrl* parent;
    wxListCtrl* child;
    Cursor* parent_stream;
    Cursor* child_stream;
    std::string on;
    int rows;
};
std::vector<Drill> g_drill;

// Editing (owner go 2026-12-16). No second write path: a cell edit is staged
// through the data seam (in-process: the Workbench's stage_field_edit, field
// rules, width, gates, "changed while open", TABLE buffer), and Commit / Roll
// back are the engine's own COMMIT / ROLLBACK on that table. The grid shows
// staged values because the tuple builder overlays the TABLE buffer.
struct Edit {
    wxListCtrl* grid;
    Cursor* stream;
    int slot;
    int rows;
    Provider* data;
    int col = -1;
    int guess = -1;
    std::function<void()> changed;   // on_edited
    std::function<bool()> typed;
};
// Something for Commit edits to write and Roll back to drop.
bool has_changes(const Edit& e) {
    if (e.typed && e.typed()) return true;
    if (!g_data.count(e.grid)) return false;   // its window is closing
    const auto n = e.data->staged(e.slot);
    return n.here || n.elsewhere;
}
std::vector<std::unique_ptr<Edit>> g_edits;

// What each grid shows besides its rows (DQ-0134): leading columns, the page
// offset, and the cursor and row count it was last read with (so options and
// paging can read it again).
struct View {
    Options opts;
    std::size_t skip = 0;
    Cursor* stream = nullptr;
    std::size_t rows = 20;
    int lead = 0;          // leading columns now on screen (Record, State)
    std::vector<std::vector<std::string>> text;   // Options::keep_text
};
std::map<wxListCtrl*, View> g_view;

int lead_of(wxListCtrl* g) {
    const auto it = g_view.find(g);
    return it == g_view.end() ? 0 : it->second.lead;
}

std::string state_text(Cursor::RowState st) {
    switch (st) {
    case Cursor::RowState::Deleted:       return tr("Deleted");
    case Cursor::RowState::DeletePending: return tr("Delete pending");
    case Cursor::RowState::Buffered:      return tr("Buffered");
    case Cursor::RowState::Current:       break;
    }
    return tr("Current");
}

// Cursors handed over by bind(); the grid owns them.
struct Owned {
    std::unique_ptr<Cursor> cursor;
    std::size_t rows = 20;
};
std::map<wxListCtrl*, Owned> g_owned;

// Pages to be made when they are first shown (later()).
struct Later { wxWindow* page; std::function<void()> make; };
std::vector<Later> g_later;
bool g_making = false;          // no list is read before its page is whole
wxFrame* g_follow = nullptr;    // the window status_follow was called for
bool g_held = false;            // hold(): the tables are closed for a moment
bool g_started = false;         // fill_start was called: a page made now is dressed here

Provider* data_of(wxListCtrl* g) {
    const auto it = g_data.find(g);
    return it == g_data.end() ? nullptr : it->second;
}

const Bound* bound_of(wxListCtrl* g) {
    for (const auto& b : g_bound) if (b.grid == g) return &b;
    return nullptr;
}

// AIF-201 D5a (2026-12-16). A grid shows a table the way the table describes
// itself: DESCRIBE's caption heads the column, the stored format (a TRANSFORM
// picture) shapes the cell, the align hint aligns it, FIT's width sizes it,
// and a hidden field gets a zero-width column. A table with nothing stored
// shows its field names and raw values, as before. One description per work
// area, read once per fill.
const cli::fielddisp::FieldDescription*
describe_col(Provider& data, std::map<int, std::vector<cli::fielddisp::FieldDescription>>& cache,
             const dottalk::TupleColumn& c) {
    if (c.area_slot < 0 || c.field.empty()) return nullptr;
    auto it = cache.find(c.area_slot);
    if (it == cache.end())
        it = cache.emplace(c.area_slot, data.describe(c.area_slot)).first;
    auto up = [](std::string v) {
        for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return v;
    };
    const std::string want = up(c.field);
    for (const auto& d : it->second) if (up(d.name) == want) return &d;
    return nullptr;
}

void dress(wxWindow* w) {
    if (g_host.dress) g_host.dress(w);
}

void status_from(wxFrame* f, const Bound& b, bool go_selected) {
    if (b.slot < 0) return;
    std::uint64_t rn = 0;
    if (go_selected) {
        const long sel = b.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (sel >= 0) rn = static_cast<std::uint64_t>(b.grid->GetItemData(sel));
    }
    f->SetStatusText(wxString::FromUTF8(b.stream->status(rn).c_str()));
}

void drill(const Drill& d) {
    std::string val;
    char type = 'C';
    if (!d.parent_stream->field_text(d.on, val, type)) return;
    Provider* data = data_of(d.child);
    if (!data) return;
    const bool num = type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y';
    const std::string expr = d.on + " = " + (num ? (val.empty() ? std::string("0") : val)
                                                 : "\"" + val + "\"");
    // The child's own cursor reads (R70.5: its area drives and is the
    // relation anchor), then the parent is the current table again.
    d.child_stream->set_filter(expr);
    fill(d.child, *d.child_stream, static_cast<std::size_t>(d.rows), *data);
    d.parent_stream->focus();
    // A child that is itself a parent on this page passes the drill on.
    for (const auto& n : g_drill)
        if (n.parent == d.child && d.child->GetItemCount() > 0) {
            d.child->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            break;
        }
}

void edit_refill(Edit& e, long keep_row) {
    fill(e.grid, *e.stream, static_cast<std::size_t>(e.rows), *e.data);
    if (keep_row >= 0 && keep_row < e.grid->GetItemCount()) {
        e.grid->SetItemState(keep_row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        e.grid->EnsureVisible(keep_row);
    }
    if (e.changed) e.changed();
}

void edit_say(wxWindow* w, const std::string& text) {
    uidef::words::tell(w, wxString::FromUTF8(text.c_str()), wxString::FromUTF8(g_host.title.c_str()));
}

void edit_cell(Edit& e, long row) {
    if (row < 0) return;
    auto it = g_grid_cols.find(e.grid);
    if (it == g_grid_cols.end() || it->second.empty()) return;
    const int lead = lead_of(e.grid);   // Record / State columns come first
    if (e.col < 0 || e.col >= lead + static_cast<int>(it->second.size())) {
        // No column from the pointer (keyboard, or a platform whose list
        // control cannot hit-test a column): ask which field.
        wxArrayString names;
        for (int c = 0; c < e.grid->GetColumnCount(); ++c) {
            wxListItem li; li.SetMask(wxLIST_MASK_TEXT);
            e.grid->GetColumn(c, li);
            names.Add(li.GetText());
        }
        wxSingleChoiceDialog pick(e.grid, trw("Which field?"), trw("Edit value"), names);
        uidef::words::name_buttons(&pick);
        if (e.guess >= 0 && e.guess < static_cast<int>(names.size())) pick.SetSelection(e.guess);
        if (pick.ShowModal() != wxID_OK) return;
        e.col = pick.GetSelection();
    }
    if (e.col < lead) { edit_say(e.grid, tr("Only this table's own fields can be edited here.")); return; }
    const auto& tc = it->second[static_cast<std::size_t>(e.col - lead)];
    if (tc.area_slot != e.slot) { edit_say(e.grid, tr("Only this table's own fields can be edited here.")); return; }
    const auto rn = static_cast<std::uint64_t>(e.grid->GetItemData(row));
    if (!rn) return;
    auto& data = *e.data;
    const auto fv = data.edit_begin(e.slot, rn, tc.field);
    std::map<int, std::vector<cli::fielddisp::FieldDescription>> described;
    const auto* d = describe_col(data, described, tc);
    if (!fv.error.empty() || !fv.editable) { edit_say(e.grid, why_locked(d, fv)); return; }
    const char type = d ? d->type : 'C';
    wxTextEntryDialog dlg(e.grid, trw("New value. It is staged: Commit edits writes it, Roll back drops it."),
                          wxString::FromUTF8(fv.title.c_str()),
                          wxString::FromUTF8(uidef::datetext::shown(type, fv.text).c_str()));
    uidef::words::name_buttons(&dlg);
    dress(&dlg);
    if (dlg.ShowModal() != wxID_OK) return;
    const std::string err = data.edit_stage(e.slot, fv, uidef::datetext::typed(type, std::string(dlg.GetValue().utf8_str())));
    // A refused edit (someone changed the value first, a rule, the width)
    // re-reads the grid too, so the value now stored is what shows.
    if (!err.empty()) { edit_say(e.grid, err); edit_refill(e, row); return; }
    edit_refill(e, row);
}

void edit_finish(Edit& e, bool commit) {
    const std::string said = e.data->edit_finish(e.slot, commit);
    const long keep = e.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    edit_refill(e, keep);
    edit_say(e.grid, said);
    e.grid->SetFocus();   // the button just pressed is grey now; the keys go on working
}

// DQ-0047: delete the selected row (staged) after a confirmation.
void row_delete(Edit& e) {
    const long row = e.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (row < 0) { edit_say(e.grid, tr("Select the row to delete first.")); return; }
    const auto rn = static_cast<std::uint64_t>(e.grid->GetItemData(row));
    if (!rn) return;
    auto& data = *e.data;
    const auto r = data.row_delete_begin(e.slot, rn);
    if (!r.error.empty()) { edit_say(e.grid, r.error); return; }
    if (!r.editable) { edit_say(e.grid, r.reason); return; }
    const std::string ask = tr("Delete {row}?", {{"row", r.text}}) + "\n\n" + tr("It is staged: Commit edits removes the row, Roll back keeps it.");
    wxMessageDialog sure(e.grid, wxString::FromUTF8(ask.c_str()), trw("Delete row"),
                         wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
    uidef::words::name_buttons(sure);
    if (sure.ShowModal() != wxID_YES) return;
    const std::string err = data.row_delete(e.slot, r);
    if (!err.empty()) { edit_say(e.grid, err); edit_refill(e, row); return; }
    edit_refill(e, row > 0 ? row - 1 : 0);
}

// DQ-0047: a form with one box per field the grid shows (never the key). The
// row is written at once; the server returns the key it minted, and the grid
// selects the new row when it is on the page shown.
void row_add(Edit& e) {
    auto& data = *e.data;
    const auto nr = data.row_add_begin(e.slot);
    if (!nr.error.empty()) { edit_say(e.grid, nr.error); return; }
    if (!nr.reason.empty()) { edit_say(e.grid, nr.reason); return; }
    wxDialog dlg(e.grid, wxID_ANY, trw("Add row"), wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* top = new wxBoxSizer(wxVERTICAL);
    const auto must = [&](std::size_t i) { return i < nr.required.size() && nr.required[i]; };
    bool any_must = false;
    for (std::size_t i = 0; i < nr.fields.size(); ++i) any_must |= must(i);
    top->Add(new wxStaticText(&dlg, wxID_ANY, trw("The key ({key}) is minted when the row is written. Blank fields are left out.", {{"key", nr.key}}) +
        (any_must ? "\n" + trw("Fields marked * need a value.") : wxString())), 0, wxALL, 8);
    auto* form = new wxFlexGridSizer(2, 4, 8);
    form->AddGrowableCol(1, 1);
    std::vector<wxTextCtrl*> boxes;
    for (std::size_t i = 0; i < nr.fields.size(); ++i) {
        form->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8((nr.captions[i] + (must(i) ? " *" : "")).c_str())),
                  0, wxALIGN_CENTER_VERTICAL);
        auto* box = new wxTextCtrl(&dlg, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(260, -1));
        box->SetName(wxString::FromUTF8(nr.fields[i].c_str()));
        if (i < nr.defaults.size() && !nr.defaults[i].empty())
            box->SetHint(trw("{value} if left blank", {{"value", nr.defaults[i]}}));
        else if (nr.types[i] == 'D') box->SetHint(trw("YYYY-MM-DD"));
        else if (nr.types[i] == 'L') box->SetHint(trw("T or F"));
        form->Add(box, 1, wxEXPAND);
        boxes.push_back(box);
    }
    top->Add(form, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);
    top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
    uidef::words::name_buttons(&dlg);
    dlg.SetSizerAndFit(top);
    dress(&dlg);
    if (!boxes.empty()) boxes.front()->SetFocus();   // type at once
    for (;;) {
        if (dlg.ShowModal() != wxID_OK) return;
        std::vector<std::pair<std::string, std::string>> values;
        for (std::size_t i = 0; i < boxes.size(); ++i)
            values.emplace_back(nr.fields[i], std::string(boxes[i]->GetValue().utf8_str()));
        std::string key;
        const std::string err = data.row_add(e.slot, values, key);
        // Over the grid's window: the dialog is hidden between two ShowModal()
        // calls, and a message over a hidden window brings the app's main
        // window in front of the one the grid is in.
        if (!err.empty()) { edit_say(e.grid, err); continue; }
        edit_refill(e, -1);
        const auto n = data.row_of_key(e.slot, key);
        for (long i = 0; n && i < e.grid->GetItemCount(); ++i)
            if (static_cast<std::uint64_t>(e.grid->GetItemData(i)) == n) {
                e.grid->SetItemState(i, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                                     wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
                e.grid->EnsureVisible(i);
                break;
            }
        edit_say(e.grid, tr(n ? "Added the row with {key} {value}." : "Added the row with {key} {value}; it is not on the page shown.",
                            {{"key", nr.key}, {"value", key.empty() ? tr("(not returned)") : key}}));
        return;
    }
}

// The list of this window that has the focus, or null. The generic list
// control (GTK) gives the focus to a window inside itself.
wxListCtrl* focused_list(wxWindow* top) {
    for (wxWindow* w = wxWindow::FindFocus(); w && w != top; w = w->GetParent())
        if (auto* g = dynamic_cast<wxListCtrl*>(w)) return wxGetTopLevelParent(g) == top ? g : nullptr;
    return nullptr;
}

std::vector<Edit*> edits_on_screen(wxWindow* top) {
    std::vector<Edit*> out;
    for (const auto& e : g_edits)
        if (g_data.count(e->grid) && wxGetTopLevelParent(e->grid) == top && visible(e->grid)) out.push_back(e.get());
    return out;
}

long selected(wxListCtrl* g) { return g->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); }

// The list a Copy would take its row from: the one with the focus, else the
// first on screen with a row picked.
wxListCtrl* copy_from(wxWindow* top) {
    if (wxListCtrl* g = focused_list(top)) return selected(g) >= 0 ? g : nullptr;
    for (const auto& b : g_bound)
        if (wxGetTopLevelParent(b.grid) == top && visible(b.grid) && selected(b.grid) >= 0) return b.grid;
    return nullptr;
}

} // namespace

bool can_act(wxWindow* top) { return !edits_on_screen(top).empty(); }
bool can_act(wxWindow* top, Do what) {
    const auto all = edits_on_screen(top);
    if (what != Do::Commit && what != Do::RollBack) return !all.empty();
    return std::any_of(all.begin(), all.end(), [](const Edit* e) { return has_changes(*e); });
}

void act(wxWindow* top, Do what) {
    const auto all = edits_on_screen(top);
    if (all.empty()) return;
    wxListCtrl* const at = focused_list(top);
    const auto mine = std::find_if(all.begin(), all.end(), [at](const Edit* e) { return e->grid == at; });
    const bool to_a_row = what == Do::Edit || what == Do::Add || what == Do::Delete;
    if (mine == all.end() && at && to_a_row) {
        edit_say(top, tr("The list you are in cannot be changed here. Click in the list you mean first."));
        return;
    }
    if (mine == all.end() && all.size() > 1) {
        edit_say(top, tr("More than one list here can be changed. Click in the one you mean first."));
        return;
    }
    Edit& e = mine == all.end() ? *all.front() : **mine;
    switch (what) {
    case Do::Edit: {
        const long row = selected(e.grid);
        if (row < 0) { edit_say(top, tr("Select the row to change first.")); return; }
        e.col = e.guess = -1;   // no pointer: it asks which field
        edit_cell(e, row);
        e.col = -1;
        return;
    }
    case Do::Add:      row_add(e); return;
    case Do::Delete:   row_delete(e); return;
    case Do::Commit:   edit_finish(e, true); return;
    case Do::RollBack: edit_finish(e, false); return;
    }
}

bool can_copy(wxWindow* top) { return copy_from(top) != nullptr; }

void copy_row(wxWindow* top) {
    wxListCtrl* g = copy_from(top);
    if (!g) return;
    wxString line;
    for (int c = 0, n = 0; c < g->GetColumnCount(); ++c) {
        if (g->GetColumnWidth(c) == 0) continue;   // a hidden field
        if (n++) line += "\t";
        line += g->GetItemText(selected(g), c);
    }
    if (!wxTheClipboard->Open()) return;
    wxTheClipboard->SetData(new wxTextDataObject(line));
    wxTheClipboard->Close();
}

void set_host(const Host& host) { g_host = host; }

bool dark_desktop() {
    const wxColour c = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX);
    return c.Red() * 299 + c.Green() * 587 + c.Blue() * 114 < 128000;
}

namespace {

Look g_look;

// Which row of each painted grid is bold now, and in which font.
struct Marked { long row = -1; wxFont font; };
std::map<wxListCtrl*, Marked> g_marked;

bool is_bold(const wxFont& f) { return f.IsOk() && f.GetWeight() >= wxFONTWEIGHT_BOLD; }

// Runs when the app is idle, not on the selection event: a page that handles
// that event need not pass it on, a refill drops rows without one, and a
// change of the text size (ui_text_settings.cpp) is none at all.
void mark_selected(wxListCtrl* grid, Marked& m) {
    const long now = grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    const wxFont plain = grid->GetFont();
    if (now == m.row && m.font.IsOk() && m.font == plain &&
        (now < 0 || is_bold(grid->GetItemFont(now)))) return;
    if (m.row >= 0 && m.row != now && m.row < grid->GetItemCount()) grid->SetItemFont(m.row, plain);
    if (now >= 0) grid->SetItemFont(now, plain.Bold());
    m.row = now;
    m.font = plain;
}

} // namespace

void set_look(const Look& look) { g_look = look; }
wxColour band_colour() { return g_look.on ? g_look.band : dark_desktop() ? wxColour(36, 62, 44) : wxColour(208, 232, 208); }
wxColour locked_colour() { return g_look.on ? g_look.locked : dark_desktop() ? wxColour(84, 84, 84) : wxColour(208, 208, 208); }

wxColour paper_colour() { return g_look.on ? g_look.paper : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW); }
wxColour soft_colour() { return g_look.on ? g_look.soft : wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT); }
wxColour ground_colour() { return g_look.on ? g_look.ground : wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE); }
int stripe() { return g_look.stripe; }

void paint_row(wxListCtrl* grid, long row) {
    uidef::paper::watch(grid);
    if (g_look.stripe > 0 && row / g_look.stripe % 2) grid->SetItemBackgroundColour(row, band_colour());
    if (!grid->HasFlag(wxLC_SINGLE_SEL) || g_marked.count(grid)) return;
    g_marked[grid];
    grid->Bind(wxEVT_IDLE, [grid](wxIdleEvent& e) {
        e.Skip();
        if (const auto it = g_marked.find(grid); it != g_marked.end()) mark_selected(grid, it->second);
    });
    grid->Bind(wxEVT_DESTROY, [grid](wxWindowDestroyEvent& e) {
        e.Skip();
        if (e.GetEventObject() == grid) g_marked.erase(grid);
    });
}

void repaint(wxListCtrl* grid) {
    for (long row = 0; row < grid->GetItemCount(); ++row) {
        const bool band = g_look.stripe > 0 && row / g_look.stripe % 2;
        grid->SetItemBackgroundColour(row, band ? band_colour() : grid->GetBackgroundColour());
    }
}

bool visible(wxWindow* w) {
    for (; w; w = w->GetParent()) {
        if (!w->IsShown()) return false;
        auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent());
        if (book && book->GetCurrentPage() != w) return false;
        if (w->IsTopLevel()) return true;
    }
    return false;
}

// A page with sub-tabs holds the grids of ALL its sub-tabs, so "first bound
// grid under the page" named a hidden one (the Cascade app showed
// CASCADE_Customers over the AR invoices sub-tab).
bool on_current_page(wxWindow* grid, wxWindow* page) {
    for (wxWindow* w = grid; w && w != page; w = w->GetParent()) {
        auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent());
        if (book && book->GetCurrentPage() != w) return false;
    }
    return true;
}

namespace { cli::picture::Style g_style; Moment g_moment; }

void set_style(const cli::picture::Style& style) {
    const auto& s = g_style;
    if (s.date_order == style.date_order && s.date_mark == style.date_mark && s.decimal == style.decimal && s.thousands == style.thousands) return;
    g_style = style;
    read_all_again();
}

void set_moment(Moment moment) {
    g_moment = std::move(moment);
    read_all_again();
}

std::string shown_text(const cli::fielddisp::FieldDescription* d, const std::string& raw) {
    if (!d) return raw;
    std::string v = raw;
    const auto b = v.find_first_not_of(' ');
    v.erase(0, b == std::string::npos ? v.size() : b);
    const auto e = v.find_last_not_of(' ');
    v.erase(e == std::string::npos ? 0 : e + 1);
    // A blank value stays blank: a picture over "" prints its
    // punctuation (" ,  , .") and blank N/F is SQL NULL over ODBC.
    if (v.empty()) return v;
    if (std::string moment; d->type == 'T' && g_moment && g_moment(v, d->format, g_style, moment)) return moment;
    if (d->format.empty()) return cli::picture::apply_for_type(v, d->type, d->type == 'D' ? "@D" : "", g_style);
    return cli::picture::apply_for_type(raw, d->type, d->format, g_style);
}

int shown_width(const cli::fielddisp::FieldDescription& d) {
    if (d.type == 'T' && g_moment) return std::max(d.display_width, 28);   // 12/31/2026 13:45:05 UTC+5:30
    return d.type == 'D' && d.format.empty() ? std::max(d.display_width, 10) : d.display_width;
}

std::string why_locked(const cli::fielddisp::FieldDescription* d, const uidef::data::EditField& field) {
    if (!field.error.empty()) return field.error;
    if (!field.key) return field.reason;
    return tr("{field} is made by the engine and can't be changed.", {{"field", !d ? field.field_name : d->caption.empty() ? d->name : d->caption}});
}

// next_page(max_rows) is the paging verb (contract 4c); the house clamps
// max_rows to 1..200 and the generator has already clamped RowLimit to the
// same range.
//
// R70.4. The generator declares one column per comma-separated spec, which is
// right for `alias.field` and WRONG for `*` and `alias.*`: those are one spec
// and N values, and N is a property of the SCHEMA, which the generator does
// not have. So the columns are reconciled against the engine on the first row:
// the arity comes from TupleRow::columns, the labels from DESCRIBE (AIF-201
// D5a), falling back to the engine's column name.
// A list whose columns are as wide as what is in them (screen property Fit), not
// as wide as the fields could be. Later rows can make a column wider, never
// narrower, so a width the user dragged stays.
struct Fitted { bool once = false; };
std::map<wxListCtrl*, Fitted> g_fit;
constexpr int kFitMost = 48;     // cells; a longer text is cut, and Copy row has it whole

void fit_columns(wxListCtrl* grid) { g_fit[grid] = {}; }

void fill(wxListCtrl* grid, Cursor& s, std::size_t max_rows, Provider& data) {
    uidef::paper::watch(grid);   // also a list that has no rows
    g_data[grid] = &data;
    View& view = g_view[grid];
    view.stream = &s;
    view.rows = max_rows;
    view.text.clear();
    grid->DeleteAllItems();
    if (g_making || g_held || !visible(grid)) { g_pending[grid] = Pending{&s, max_rows}; return; }
    g_pending.erase(grid);
    // keep_current: the record the table is on BEFORE the page is read (a
    // read walks the table).
    const std::uint64_t at = (view.opts.keep_current || view.opts.state_column) ? s.current_record() : 0;
    const std::uint64_t keep = view.opts.keep_current ? at : 0;
    const int lead = (view.opts.record_column ? 1 : 0) + (view.opts.state_column ? 1 : 0);
    const int rec_col = view.opts.record_column ? 0 : -1;
    const int state_col = view.opts.state_column ? (view.opts.record_column ? 1 : 0) : -1;
    const auto rows = view.skip ? s.page_from(view.skip, max_rows) : s.page(max_rows);
    // The row's record number, from the tuple's own provenance, so a click can
    // position the table (status bar follows the grid).
    auto recno_of = [](const dottalk::TupleRow& t) -> std::uint64_t {
        for (const auto& fr : t.fragments)
            if (fr.recno > 0 && !t.columns.empty() && fr.area_slot == t.columns[0].area_slot)
                return static_cast<std::uint64_t>(fr.recno);
        return 0;
    };
    auto deleted_of = [](const dottalk::TupleRow& t) {
        for (const auto& fr : t.fragments)
            if (!t.columns.empty() && fr.area_slot == t.columns[0].area_slot) return fr.deleted;
        return false;
    };
    std::vector<Cursor::RowState> states;
    if (state_col >= 0) {
        std::vector<std::uint64_t> recs;
        recs.reserve(rows.size());
        for (const auto& t : rows) recs.push_back(recno_of(t));
        states = s.states(recs);
        states.resize(rows.size(), Cursor::RowState::Current);
    }
    view.lead = lead;
    long row = 0;
    bool reconciled = false;
    std::map<int, std::vector<cli::fielddisp::FieldDescription>> described;
    std::vector<const cli::fielddisp::FieldDescription*> descs;
    const int cell = std::max(1, grid->GetCharWidth());
    // Drawn once, when the rows are in. The Windows list control redraws what is
    // on screen for each row added below it: measured on Grimwood 2026-12-25,
    // 200 rows took 5 s for a query of 0.1 s, 19 rows 0.4 s.
    std::optional<wxWindowUpdateLocker> still(grid);
    std::vector<int> widest;
    auto shown = [&](std::size_t c, const std::string& raw) {
        std::string out = shown_text(c < descs.size() ? descs[c] : nullptr, raw);
        if (c >= widest.size()) widest.resize(c + 1, 0);
        widest[c] = std::max(widest[c], cli::fielddisp::text_cells(out));
        return out;
    };
    for (std::size_t ri = 0; ri < rows.size(); ++ri) {
        const auto& t = rows[ri];
        if (t.values.empty()) continue;
        if (!reconciled) {
            const int have = grid->GetColumnCount();
            const int want = static_cast<int>(t.values.size());
            for (int c = have; c < lead + want; ++c)
                grid->InsertColumn(c, wxEmptyString, wxLIST_FORMAT_LEFT, 90);
            auto head = [&](int c, const wxString& text, int cells, bool right) {
                wxListItem col;
                col.SetMask(wxLIST_MASK_TEXT | wxLIST_MASK_FORMAT);
                col.SetText(text);
                col.SetAlign(right ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT);
                grid->SetColumn(c, col);
                grid->SetColumnWidth(c, (cells * 6 / 5 + 2) * cell);
            };
            if (rec_col >= 0) head(rec_col, trw("Record"), 8, true);
            if (state_col >= 0) head(state_col, trw("State"), 14, false);
            descs.assign(static_cast<std::size_t>(want), nullptr);
            for (int c = 0; c < want; ++c) {
                const auto uc = static_cast<std::size_t>(c);
                if (uc >= t.columns.size()) continue;
                const auto* d = describe_col(data, described, t.columns[uc]);
                descs[uc] = d;
                std::string nm = t.columns[uc].name;
                if (d) nm = d->caption.empty() ? d->name : d->caption;
                if (nm.empty()) continue;
                const int gc = lead + c;
                wxListItem col;
                col.SetMask(wxLIST_MASK_TEXT | wxLIST_MASK_FORMAT);
                col.SetText(wxString::FromUTF8(nm.c_str()));
                col.SetAlign(d && d->align == "right" ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT);
                grid->SetColumn(gc, col);
                if (d && !(g_fit.count(grid) && g_fit[grid].once)) {
                    const int cells = d->hidden ? 0
                        : std::max(shown_width(*d), cli::fielddisp::text_cells(nm));
                    grid->SetColumnWidth(gc, cells == 0 ? 0 : (cells * 6 / 5 + 2) * cell);
                }
            }
            g_grid_cols[grid] = t.columns;
            reconciled = true;
        }
        const std::uint64_t rn = recno_of(t);
        // A plain row is blank; "Current" is the record pointer's row, as in
        // xBase and the Workbench's own grid (DQ-0135).
        auto state_of = [&]() {
            Cursor::RowState st = ri < states.size() ? states[ri] : Cursor::RowState::Current;
            if (st == Cursor::RowState::Current && deleted_of(t)) st = Cursor::RowState::Deleted;
            if (st == Cursor::RowState::Current) return rn && rn == at ? trw("Current") : wxString();
            return wxString::FromUTF8(state_text(st).c_str());
        };
        const wxString first = rec_col == 0 ? (rn ? wxString::Format("%llu", static_cast<unsigned long long>(rn)) : wxString())
                             : state_col == 0 ? state_of()
                             : wxString::FromUTF8(shown(0, t.values[0]).c_str());
        const long i = grid->InsertItem(row, first);
        if (rn) grid->SetItemData(i, static_cast<wxUIntPtr>(rn));
        paint_row(grid, i);
        if (state_col > 0) grid->SetItem(i, state_col, state_of());
        for (std::size_t c = (lead == 0 ? 1 : 0); c < t.values.size(); ++c)
            grid->SetItem(i, lead + static_cast<int>(c),
                          wxString::FromUTF8(shown(c, t.values[c]).c_str()));
        if (view.opts.keep_text) {
            view.text.emplace_back();
            for (std::size_t c = 0; c < t.values.size(); ++c) view.text.back().push_back(shown(c, t.values[c]));
        }
        ++row;
    }
    if (!reconciled && grid->GetColumnCount() == 1) {     // no row, so no columns yet: say so, not "V_WAITING.*"
        wxListItem head;
        head.SetMask(wxLIST_MASK_TEXT);
        head.SetText(trw("Nothing here"));
        grid->SetColumn(0, head);
        grid->SetColumnWidth(0, 16 * cell);
    }
    if (const auto fit = g_fit.find(grid); fit != g_fit.end() && row > 0) {
        for (std::size_t c = 0; c < widest.size(); ++c) {
            const int gc = lead + static_cast<int>(c);
            if (gc >= grid->GetColumnCount() || (c < descs.size() && descs[c] && descs[c]->hidden)) continue;
            wxListItem head;
            head.SetMask(wxLIST_MASK_TEXT);
            grid->GetColumn(gc, head);
            const int cells = std::max(std::min(widest[c], kFitMost), static_cast<int>(head.GetText().length()));
            const int width = (cells * 6 / 5 + 2) * cell;
            if (!fit->second.once || width > grid->GetColumnWidth(gc)) grid->SetColumnWidth(gc, width);
        }
        fit->second.once = true;
    }
    still.reset();
    if (keep) {
        for (long i = 0; i < grid->GetItemCount(); ++i)
            if (static_cast<std::uint64_t>(grid->GetItemData(i)) == keep) {
                grid->SetItemState(i, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                                   wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
                grid->EnsureVisible(i);
                break;
            }
    }
}

void set_options(wxListCtrl* grid, const Options& options) {
    View& v = g_view[grid];
    v.opts = options;
    g_grid_cols.erase(grid);
    grid->DeleteAllItems();
    grid->DeleteAllColumns();
    v.lead = 0;
    Provider* data = data_of(grid);
    if (v.stream && data) fill(grid, *v.stream, v.rows, *data);
}

std::vector<ShownField> record_text(wxListCtrl* grid, long row) {
    std::vector<ShownField> out;
    const auto v = g_view.find(grid);
    const auto cols = g_grid_cols.find(grid);
    if (v == g_view.end() || cols == g_grid_cols.end() || row < 0 ||
        row >= static_cast<long>(v->second.text.size())) return out;
    const auto& text = v->second.text[static_cast<std::size_t>(row)];
    for (std::size_t c = 0; c < text.size() && c < cols->second.size(); ++c) {
        const auto& tc = cols->second[c];
        out.push_back({tc.field.empty() ? tc.name : tc.field, text[c]});
    }
    return out;
}

long page_to(wxListCtrl* grid, std::size_t skip) {
    View& v = g_view[grid];
    v.skip = skip;
    Provider* data = data_of(grid);
    if (!v.stream || !data) return 0;
    fill(grid, *v.stream, v.rows, *data);
    return grid->GetItemCount();
}

std::size_t skip_of(wxListCtrl* grid) {
    const auto it = g_view.find(grid);
    return it == g_view.end() ? 0 : it->second.skip;
}

void fill_pending(bool from_tab) {
    if (g_held) return;
    std::vector<wxListCtrl*> due;
    for (const auto& [g, p] : g_pending)
        if (visible(g) && !(from_tab && g_self_refill.count(g))) due.push_back(g);
    // A drill-down child whose master is still unread waits: the master's
    // first row reads it, filtered (else it is read twice, once unfiltered).
    if (g_drill_parent)
        due.erase(std::remove_if(due.begin(), due.end(), [](wxListCtrl* g) {
            wxListCtrl* m = g_drill_parent(g);
            return m && g_pending.count(m) && visible(m);
        }), due.end());
    for (wxListCtrl* g : due) {
        const auto it = g_pending.find(g);
        if (it == g_pending.end()) continue;   // read meanwhile by a drill-down
        const Pending p = it->second;
        Provider* data = data_of(g);
        if (!data) continue;
        fill(g, *p.stream, p.rows, *data);
        if (g_on_filled) g_on_filled(g);
    }
    if (!due.empty() && g_after_fill) g_after_fill();
}

bool fill_if_pending(wxListCtrl* g) {
    if (g_held) return false;
    const auto it = g_pending.find(g);
    if (it == g_pending.end()) return false;
    const Pending p = it->second;
    Provider* data = data_of(g);
    if (!data) return false;
    fill(g, *p.stream, p.rows, *data);
    if (g_on_filled) g_on_filled(g);
    if (g_after_fill) g_after_fill();
    return true;
}

namespace {
using Since = Cursor::Since;

Since since(wxListCtrl* g) {
    const auto v = g_view.find(g);
    return v == g_view.end() || !v->second.stream ? Since::Unknown : v->second.stream->since_read();
}

// The same grid read again, with the same row selected (which moves the lists
// that follow it).
void read_again(wxListCtrl* g) {
    const View& v = g_view.at(g);
    const long keep = selected(g);
    fill(g, *v.stream, v.rows, *data_of(g));
    if (keep >= 0 && keep < g->GetItemCount()) {
        g->SetItemState(keep, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        g->EnsureVisible(keep);
    }
}

// The lists on screen that no edit row re-reads: a tab change brought them
// back. One is read again when its table changed. One that cannot tell is read
// again when it follows a list that kept its rows: that list used to be read
// each time, and moved this one with it. Reports are reread_live's.
void reread_changed(wxWindow* top) {
    if (g_held) return;
    bool any = false;
    const std::vector<Bound> all = g_bound;   // the masters come first
    for (const auto& b : all) {
        if (!g_view.count(b.grid) || !data_of(b.grid) || g_pending.count(b.grid) || g_self_refill.count(b.grid) ||
            g_live.count(b.grid) || wxGetTopLevelParent(b.grid) != top || !visible(b.grid)) continue;
        wxListCtrl* const master = g_drill_parent ? g_drill_parent(b.grid) : nullptr;
        const bool follows = master && visible(master);
        if (follows && g_self_refill.count(master) && since(master) != Since::Same) continue;   // its re-read moves this one
        const Since s = since(b.grid);
        if (s == Since::Same || (s == Since::Unknown && !(follows && since(master) == Since::Same))) continue;
        read_again(b.grid);
        any = true;
    }
    if (any && g_after_fill) g_after_fill();
}

// The reports on screen in this window, read again with the same row selected.
// One never read yet is left to fill_pending, and one whose tables are as they
// were keeps its rows.
void reread_live(wxWindow* top) {
    if (g_held) return;
    bool any = false;
    const std::set<wxListCtrl*> live = g_live;
    for (wxListCtrl* g : live) {
        const auto v = g_view.find(g);
        Provider* data = data_of(g);
        if (v == g_view.end() || !v->second.stream || !data || g_pending.count(g) ||
            wxGetTopLevelParent(g) != top || !visible(g) || since(g) == Since::Same) continue;
        read_again(g);
        any = true;
    }
    if (any && g_after_fill) g_after_fill();
}
} // namespace

void reread_on_show(wxListCtrl* grid) { g_live.insert(grid); }

void hold(bool on) { g_held = on; }

void read_all_again() {
    const std::vector<Bound> all = g_bound;   // the masters come first
    for (const auto& b : all) {
        const auto v = g_view.find(b.grid);
        Provider* data = data_of(b.grid);
        if (v == g_view.end() || !v->second.stream || !data) continue;
        // One not on screen is remembered by fill() and read when it shows.
        if (!visible(b.grid)) { fill(b.grid, *v->second.stream, v->second.rows, *data); continue; }
        wxListCtrl* const master = g_drill_parent ? g_drill_parent(b.grid) : nullptr;
        if (master && visible(master)) {
            // Its master's selected row reads it; a master with no row has no rows for it.
            if (master->GetItemCount() == 0) b.grid->DeleteAllItems();
            continue;
        }
        const long was = selected(b.grid);
        const wxString key = was < 0 ? wxString() : b.grid->GetItemText(was);
        fill(b.grid, *v->second.stream, v->second.rows, *data);
        // The same row by its first column, because a step can add and drop rows.
        const long found = key.empty() ? -1 : b.grid->FindItem(-1, key);
        const long pick = std::min<long>(found >= 0 ? found : was, b.grid->GetItemCount() - 1);
        if (pick >= 0) {
            b.grid->SetItemState(pick, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            b.grid->EnsureVisible(pick);
        } else if (g_on_filled) g_on_filled(b.grid);
        for (const auto& e : g_edits) if (e->grid == b.grid && e->changed) e->changed();
    }
    if (g_after_fill) g_after_fill();
}

bool selected_field(wxWindow* top, const std::string& field, std::string& value, char* type) {
    std::vector<wxListCtrl*> look;
    if (wxListCtrl* g = focused_list(top)) look.push_back(g);
    for (const auto& b : g_bound)
        if (wxGetTopLevelParent(b.grid) == top && visible(b.grid)) look.push_back(b.grid);
    for (wxListCtrl* g : look) {
        const Bound* b = bound_of(g);
        const long row = selected(g);
        if (!b || row < 0) continue;
        (void)b->stream->status(static_cast<std::uint64_t>(g->GetItemData(row)));   // another list may have moved the table
        char letter = 'C';
        if (!b->stream->field_text(field, value, letter)) continue;
        if (type) *type = letter;
        return true;
    }
    return false;
}

std::string list_page(wxWindow* top, const std::string& title, const std::string& foot) {
    wxListCtrl* g = focused_list(top);
    for (const auto& b : g_bound) {
        if (g) break;
        if (wxGetTopLevelParent(b.grid) == top && visible(b.grid)) g = b.grid;
    }
    if (!g || g->GetItemCount() == 0) return {};
    const auto safe = [](const wxString& s) {
        std::string out;
        for (const char c : std::string(s.utf8_str()))
            out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : std::string(1, c);
        return out;
    };
    std::vector<int> cols;
    for (int c = 0; c < g->GetColumnCount(); ++c) if (g->GetColumnWidth(c) != 0) cols.push_back(c);   // 0: a hidden field
    const auto line = [&](const char* tag, const std::function<wxString(int)>& cell) {
        std::string out = "<tr>";
        for (const int c : cols) {
            wxListItem head;
            head.SetMask(wxLIST_MASK_FORMAT);
            g->GetColumn(c, head);
            out += std::string("<") + tag + (head.GetAlign() == wxLIST_FORMAT_RIGHT ? " class=\"n\">" : ">") + safe(cell(c)) + "</" + tag + ">";
        }
        return out + "</tr>\n";
    };
    // The page the list is on names it, innermost last: "Reports / Sales by boat".
    wxString name = wxString::FromUTF8(title.c_str());
    std::vector<wxString> tabs;
    for (wxWindow* w = g; w && w != top; w = w->GetParent())
        if (auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent()))
            if (const int at = book->FindPage(w); at != wxNOT_FOUND) tabs.insert(tabs.begin(), wxStripMenuCodes(book->GetPageText(static_cast<std::size_t>(at))));
    for (std::size_t i = 0; i < tabs.size(); ++i) name = i ? name + " / " + tabs[i] : tabs[i];
    std::string out = "<!DOCTYPE html>\n<html lang=\"" + std::string(uidef::words::language()) + "\"><head><meta charset=\"utf-8\"><title>" + safe(name) + "</title>\n<style>"
        "body{font:14px/1.4 sans-serif;margin:2em}table{border-collapse:collapse}th,td{border-bottom:1px solid #bbb;padding:3px 10px;text-align:left}"
        ".n{text-align:right}tr:nth-child(even) td{background:#edf5ed}</style></head><body>\n<h1>" + safe(name) + "</h1>\n<p>" +
        safe(wxString::FromUTF8(title.c_str())) + "</p>\n<table>\n<thead>" + line("th", [&](int c) {
            wxListItem head;
            head.SetMask(wxLIST_MASK_TEXT);
            g->GetColumn(c, head);
            return head.GetText();
        }) + "</thead>\n<tbody>\n";
    for (long r = 0; r < g->GetItemCount(); ++r) out += line("td", [&](int c) { return g->GetItemText(r, c); });
    const std::string many = std::to_string(g->GetItemCount());
    const auto view = g_view.find(g);
    const bool full = view != g_view.end() && static_cast<std::size_t>(g->GetItemCount()) >= view->second.rows;
    return out + "</tbody></table>\n<p>" + safe(trw(full ? "The first {n} rows; the list shows no more." : "{n} row(s).", {{"n", many}})) + "</p>\n<p>" +
           safe(wxString::FromUTF8(foot.c_str())) + "</p>\n</body></html>\n";
}

void fill_start(wxWindow* top) {
    g_started = true;
    fill_pending(false);
    top->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [top](wxBookCtrlEvent& ev) {
        ev.Skip();
        // Bound last, so called first: the other handlers of this event find
        // the page made. An editable list made just now was not here to hear
        // it, so it is read with the rest.
        const bool made = make_shown(top);
        top->CallAfter([top, made] { reread_live(top); fill_pending(!made); reread_changed(top); });
    });
    top->Bind(wxEVT_ACTIVATE, [top](wxActivateEvent& ev) {
        ev.Skip();
        if (ev.GetActive() && !g_live.empty()) top->CallAfter([top] { reread_live(top); });
    });
}

void bind_status(wxListCtrl* grid, Cursor& cursor, int slot) {
    for (auto& b : g_bound)
        if (b.grid == grid) { b.stream = &cursor; b.slot = slot; return; }
    g_bound.push_back({grid, &cursor, slot});
}

void add_drill(wxListCtrl* parent, wxListCtrl* child, Cursor& parent_cursor,
               Cursor& child_cursor, const std::string& on, int rows) {
    g_drill.push_back({parent, child, &parent_cursor, &child_cursor, on, rows});
}

namespace {

// A row click on this grid: the status bar, and the lists that follow it.
void follow_clicks(wxFrame* f, wxListCtrl* grid) {
    // Looked up when the row is clicked, not copied here, so a grid that is
    // rebound to another cursor reports the new one.
    grid->Bind(wxEVT_LIST_ITEM_SELECTED, [f, grid](wxListEvent& e) {
        if (const Bound* bb = bound_of(grid)) {
            const Bound now = *bb;
            status_from(f, now, true);
            for (const auto& d : g_drill)
                if (d.parent == grid) drill(d);
            status_from(f, now, false);
        }
        e.Skip();
    });
}

void make(const Later& l) {
    wxWindowUpdateLocker still(l.page);
    const std::size_t had = g_bound.size();
    g_making = true;
    if (g_started && g_host.page) g_host.page(l.page, l.make);
    else l.make();
    g_making = false;
    if (g_follow)
        for (std::size_t i = had; i < g_bound.size(); ++i) follow_clicks(g_follow, g_bound[i].grid);
    if (!g_started) return;    // the window is laid out as a whole
    l.page->Layout();
    l.page->SendSizeEvent();   // a scrolled page measures what it holds
}

// Make the pages of this window that pass, one at a time: make() may change g_later.
bool make_pages(wxWindow* top, const std::function<bool(wxWindow*)>& wanted) {
    bool any = false;
    for (;;) {
        const auto it = std::find_if(g_later.begin(), g_later.end(), [&](const Later& l) {
            return top->IsDescendant(l.page) && wanted(l.page); });
        if (it == g_later.end()) return any;
        const Later now = std::move(*it);
        g_later.erase(it);
        make(now);
        any = true;
    }
}

} // namespace

void later(wxWindow* page, std::function<void()> make) {
    g_later.push_back({page, std::move(make)});
    page->Bind(wxEVT_DESTROY, [page](wxWindowDestroyEvent& e) {
        e.Skip();
        if (e.GetEventObject() == page)
            g_later.erase(std::remove_if(g_later.begin(), g_later.end(), [page](const Later& l) { return l.page == page; }),
                          g_later.end());
    });
}

bool make_shown(wxWindow* top) {
    return make_pages(top, [top](wxWindow* page) { return on_current_page(page, top); });
}

bool make_all(wxWindow* top) {
    return make_pages(top, [](wxWindow*) { return true; });
}

void status_follow(wxFrame* f) {
    g_follow = f;
    for (const auto& b : g_bound) follow_clicks(f, b.grid);
    for (const auto& d : g_drill)
        if (d.parent->GetItemCount() > 0)
            d.parent->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    // A parent read later (it was not on screen at start) picks its first row
    // the same way, so its children follow it.
    g_on_filled = [](wxListCtrl* g) {
        if (g->GetItemCount() == 0 ||
            g->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) >= 0) return;
        for (const auto& d : g_drill)
            if (d.parent == g) {
                g->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
                return;
            }
    };
    g_drill_parent = [](wxListCtrl* g) -> wxListCtrl* {
        for (const auto& d : g_drill) if (d.child == g) return d.parent;
        return nullptr;
    };
    g_after_fill = [f] {
        for (const auto& b : g_bound)
            // This window's own grids only: a default form (uidef_form.cpp) is
            // another window over a table this one may be showing.
            if (wxGetTopLevelParent(b.grid) == f && visible(b.grid)) { status_from(f, b, true); return; }
    };
    f->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [f](wxBookCtrlEvent& e) {
        e.Skip();
        auto* nb = dynamic_cast<wxBookCtrlBase*>(e.GetEventObject());
        wxWindow* page = nb ? nb->GetCurrentPage() : nullptr;
        if (!page) return;
        for (const auto& b : g_bound)
            if (page->IsDescendant(b.grid) && on_current_page(b.grid, page)) {
                status_from(f, b, true);
                return;
            }
    });
    if (!g_bound.empty()) status_from(f, g_bound.front(), false);
}

void edit_wire(wxListCtrl* grid, Cursor& s, int slot, int rows,
               wxButton* commit, wxButton* rollback, wxButton* add, wxButton* del,
               Provider& data) {
    g_data[grid] = &data;
    g_edits.push_back(std::make_unique<Edit>(Edit{grid, &s, slot, rows, &data}));
    Edit* e = g_edits.back().get();
    g_self_refill.insert(grid);
    // The column is where the pointer is when the row is activated. A mouse
    // handler on the control is not portable: the generic wxListCtrl (GTK)
    // delivers clicks to an inner window, not to the control.
    grid->Bind(wxEVT_LIST_ITEM_ACTIVATED, [e](wxListEvent& ev) {
        int flags = 0; long col = -1;
        const wxPoint at = e->grid->ScreenToClient(wxGetMousePosition());
        e->col = (e->grid->HitTest(at, flags, &col) >= 0 && col >= 0) ? static_cast<int>(col) : -1;
        e->guess = -1;
        for (int c = 0, x = 0; c < e->grid->GetColumnCount(); ++c) {
            x += e->grid->GetColumnWidth(c);
            if (at.x < x) { e->guess = c; break; }
        }
        edit_cell(*e, ev.GetIndex());
        e->col = -1;
    });
    grid->Bind(wxEVT_LIST_KEY_DOWN, [e](wxListEvent& ev) {
        if (ev.GetKeyCode() == WXK_F2) {
            e->col = -1;
            edit_cell(*e, e->grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));
        }
        else if (ev.GetKeyCode() == WXK_DELETE) row_delete(*e);
        else ev.Skip();
    });
    if (commit) commit->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { edit_finish(*e, true); });
    if (rollback) rollback->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { edit_finish(*e, false); });
    for (wxButton* b : {commit, rollback})
        if (b) b->Bind(wxEVT_UPDATE_UI, [e](wxUpdateUIEvent& ev) { ev.Enable(has_changes(*e)); });
    if (add) add->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { row_add(*e); });
    if (del) del->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { row_delete(*e); });
    // Owner 2026-12-17: refreshing is automatic, not a button. Besides the
    // re-reads after an edit, Commit, Roll back, Add and Delete, the grid
    // re-reads whenever a tab change brings it on screen, if anything was
    // written to its table since (by anyone) or its cursor cannot tell. A tab change is a command event, so it reaches the
    // top-level window from any notebook depth; one bind there per grid.
    // Staged changes stay staged and still show.
    if (wxWindow* top = wxGetTopLevelParent(grid))
        top->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [e](wxBookCtrlEvent& ev) {
            ev.Skip();
            e->grid->CallAfter([e] {
                if (!visible(e->grid)) return;
                // Never read yet (not on screen at start): its first read.
                if (fill_if_pending(e->grid)) return;
                // Nothing changed since: the rows, the row picked and the
                // place scrolled to stay as they were left.
                if (since(e->grid) == Since::Same) return;
                edit_refill(*e, e->grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));
            });
        });
}

void on_edited(wxListCtrl* grid, std::function<void()> changed, std::function<bool()> typed) {
    for (auto& e : g_edits) if (e->grid == grid) { e->changed = changed; e->typed = typed; }
}

Cursor& bind(wxListCtrl* grid, std::unique_ptr<Cursor> cursor, std::size_t max_rows,
             Provider& data, const Options& options) {
    g_view[grid].opts = options;
    if (g_owned.count(grid)) return rebind(grid, std::move(cursor));
    Owned& o = g_owned[grid];
    o.cursor = std::move(cursor);
    o.rows = max_rows;
    Cursor& c = *o.cursor;
    bind_status(grid, c, c.slot());
    fill(grid, c, max_rows, data);
    return c;
}

Cursor& rebind(wxListCtrl* grid, std::unique_ptr<Cursor> cursor) {
    const auto it = g_owned.find(grid);
    Provider* data = data_of(grid);
    if (!data) throw std::logic_error("uidef::grid::rebind: grid has no provider; bind() it first");
    if (it == g_owned.end()) {
        // Filled but never handed a cursor (a generated grid): bind it now,
        // with the provider it last read through.
        return uidef::grid::bind(grid, std::move(cursor), 20, *data);
    }
    Cursor* old = it->second.cursor.get();
    Cursor& now = *cursor;
    const int slot = now.slot();
    // Every registration follows the new cursor before the old one dies.
    for (auto& b : g_bound) if (b.grid == grid) { b.stream = &now; b.slot = slot; }
    for (auto& d : g_drill) {
        if (d.parent_stream == old) d.parent_stream = &now;
        if (d.child_stream == old) d.child_stream = &now;
    }
    for (auto& e : g_edits) if (e->grid == grid) { e->stream = &now; e->slot = slot; }
    if (auto p = g_pending.find(grid); p != g_pending.end()) p->second.stream = &now;
    it->second.cursor = std::move(cursor);   // the old cursor is dropped here
    // R146: the grid's structure belongs to the AREA. Columns go, and the next
    // fill reconciles them again from the new area's first row and DESCRIBE.
    g_grid_cols.erase(grid);
    grid->DeleteAllItems();
    grid->DeleteAllColumns();
    g_view[grid].skip = 0;   // a new table starts on its first page
    g_view[grid].lead = 0;
    fill(grid, now, it->second.rows, *data);
    return now;
}

wxSizer* edit_row(wxListCtrl* grid, Cursor& cursor, int slot, int rows, wxWindow* parent, Provider& data) {
    // The hint sits on its own line and wraps to the window's width, and the
    // buttons flow onto a new line when they do not fit, so the row reflows at
    // every text size (8..32 pt, owner 2026-12-18).
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* buttons = new wxWrapSizer(wxHORIZONTAL, 0);   // 0: the last button keeps its size
    auto* hint = new wxStaticText(parent, wxID_ANY,
        trw("Double-click a cell (or F2) to stage a new value; the Delete key stages removing the row."),
        wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);
    hint->SetMinSize(wxSize(1, -1));
    // Wrap to the width the sizer gave the hint; a new wrap changes only its
    // height, so the re-layout does not loop.
    hint->Bind(wxEVT_SIZE, [hint, text = hint->GetLabel(), last = -1, busy = false](wxSizeEvent& e) mutable {
        e.Skip();
        const int w = e.GetSize().x, key = w * 100 + hint->GetFont().GetPointSize();
        if (busy || w <= 40 || key == last) return;
        last = key;
        busy = true;
        hint->SetLabel(text);
        hint->Wrap(w);
        hint->InvalidateBestSize();
        busy = false;
        hint->CallAfter([hint] { if (hint->GetParent()) hint->GetParent()->Layout(); });
    });
    auto* commit = new wxButton(parent, wxID_ANY, trw("Commit edits"));
    auto* rollback = new wxButton(parent, wxID_ANY, trw("Roll back"));
    // DQ-0047: Add row writes at once (the key is minted when it is written);
    // Delete row is staged like an edit.
    auto* add = new wxButton(parent, wxID_ANY, trw("Add row..."));
    auto* del = new wxButton(parent, wxID_ANY, trw("Delete row"));
    all->Add(hint, 0, wxEXPAND | wxALL, 3);
    all->Add(buttons, 0, wxEXPAND);
    for (auto* b : {add, del, commit, rollback}) buttons->Add(b, 0, wxALL, 3);
    edit_wire(grid, cursor, slot, rows, commit, rollback, add, del, data);
    return all;
}

void forget(wxListCtrl* grid) {
    g_view.erase(grid);
    g_fit.erase(grid);
    g_data.erase(grid);
    g_grid_cols.erase(grid);
    g_pending.erase(grid);
    g_self_refill.erase(grid);
    g_live.erase(grid);
    g_bound.erase(std::remove_if(g_bound.begin(), g_bound.end(),
                                 [grid](const Bound& b) { return b.grid == grid; }), g_bound.end());
    g_drill.erase(std::remove_if(g_drill.begin(), g_drill.end(), [grid](const Drill& d) {
                      return d.parent == grid || d.child == grid; }), g_drill.end());
    g_edits.erase(std::remove_if(g_edits.begin(), g_edits.end(),
                                 [grid](const std::unique_ptr<Edit>& e) { return e->grid == grid; }),
                  g_edits.end());
    g_owned.erase(grid);
}

void clear() {
    g_pending.clear();
    g_self_refill.clear();
    g_live.clear();
    g_later.clear();
    g_follow = nullptr;
    g_started = false;
    g_held = false;
    g_bound.clear();
    g_drill.clear();
    g_grid_cols.clear();
    g_data.clear();
    g_view.clear();
    g_on_filled = nullptr;
    g_after_fill = nullptr;
    g_drill_parent = nullptr;
    g_owned.clear();   // cursors hold engine state: they go before shutdown
    // g_edits stays: its handlers are bound on windows that may still exist
    // while the app closes, and each holds a pointer into it.
}

} // namespace uidef::grid
