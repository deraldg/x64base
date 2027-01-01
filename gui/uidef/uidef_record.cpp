// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the boxes of a form tied to one record: showing it, typing in place, and a designed form's own record
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_record.cpp -- see uidef_record.hpp.
#include "uidef_record.hpp"
#include "uidef_date_text.hpp"
#include "uidef_grid.hpp"
#include "uidef_words_wx.hpp"

#include <wx/wx.h>
#include <wx/display.h>
#include <wx/scrolwin.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>

namespace uidef::record {
using uidef::words::trw;
namespace {

using cli::fielddisp::FieldDescription;

constexpr std::size_t kPage = 200;   // the house's page cap (uidef_grid.cpp)

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
std::string utf8(const wxString& s) { return std::string(s.utf8_str()); }

bool same(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
        return std::toupper(x) == std::toupper(y);
    });
}

const FieldDescription* described(const std::vector<FieldDescription>& fields, const std::string& name) {
    for (const auto& d : fields) if (same(d.name, name)) return &d;
    return nullptr;
}

// A logical value as the engine or the server gives it.
bool is_true(const wxString& s) {
    const wxString v = s.Upper().Trim().Trim(false);
    return v == "T" || v == "Y" || v == ".T." || v == "TRUE";
}

} // namespace

// ---- Boxes -----------------------------------------------------------------
// A box shows the value as the grid does (formatted) until the cursor is in it;
// then it holds the stored value, which is what gets edited. Moving on stages
// the change: the seam's edit_begin / edit_stage, the same two calls the grid's
// own cell editor makes.

Boxes::Boxes(wxTopLevelWindow* window, uidef::data::Provider& data, int slot, std::string title,
             std::vector<FieldDescription> fields, Owner owner)
    : window_(window), data_(data), slot_(slot), title_(std::move(title)), fields_(std::move(fields)),
      owner_(std::move(owner)) {}

wxWindow* Boxes::window_of(const Box& b) const {
    return b.text ? static_cast<wxWindow*>(b.text) : static_cast<wxWindow*>(b.check);
}

void Boxes::add(const std::string& field, wxTextCtrl* box, bool locked) {
    boxes_.push_back(std::make_unique<Box>());
    Box* b = boxes_.back().get();
    b->field = field; b->text = box; b->locked = locked;
    box->SetEditable(false);
    // Both wait for the focus change to finish. They keep their order, so the
    // box left is staged before the next one is read.
    box->Bind(wxEVT_SET_FOCUS, [this, box, b](wxFocusEvent& e) {
        e.Skip();
        if (!busy_ && !new_) box->CallAfter([this, box, b] { if (box->HasFocus()) enter(*b); });
    });
    box->Bind(wxEVT_KILL_FOCUS, [this, box, b](wxFocusEvent& e) {
        e.Skip();
        // Gone to another program: the value waits, still being typed.
        if (!busy_) box->CallAfter([this, box, b] { if (now_ == b && !box->HasFocus() && window_->IsActive()) settle(); });
    });
    // Enter moves on to the next field, Esc puts the stored value back.
    if (!box->IsMultiLine()) box->Bind(wxEVT_TEXT_ENTER, [box](wxCommandEvent&) { box->Navigate(); });
    box->Bind(wxEVT_CHAR_HOOK, [this, box, b](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_ESCAPE && now_ == b) box->ChangeValue(loaded_);
        else e.Skip();
    });
}

void Boxes::add(const std::string& field, wxCheckBox* box, bool locked) {
    boxes_.push_back(std::make_unique<Box>());
    Box* b = boxes_.back().get();
    b->field = field; b->check = box; b->locked = locked;
    box->Enable(false);
    box->Bind(wxEVT_CHECKBOX, [this, b](wxCommandEvent& e) { e.Skip(); clicked(*b); });
}

std::string Boxes::caption(const std::string& field) const {
    const auto* d = described(fields_, field);
    return !d ? field : d->caption.empty() ? d->name : d->caption;
}

char Boxes::type_of(const std::string& field) const {
    const auto* d = described(fields_, field);
    return d ? d->type : 'C';
}

void Boxes::say(const std::string& what) {
    const Busy busy(*this);   // the message box moves the focus; that is not the user moving on
    uidef::words::tell(window_, text(what), text(title_));
}

void Boxes::enter(Box& b) {
    if (busy_ || new_ || now_ == &b) return;
    if (!settle()) return;
    const auto record = owner_.record();
    if (!record || b.locked) return;
    auto f = data_.edit_begin(slot_, record, b.field);
    if (!f.error.empty() || !f.editable) {
        if (auto* frame = dynamic_cast<wxFrame*>(window_)) frame->SetStatusText(text(uidef::grid::why_locked(described(fields_, b.field), f)));
        return;
    }
    b.text->ChangeValue(text(uidef::datetext::shown(type_of(b.field), f.text)));
    b.text->SelectAll();
    now_ = &b;
    edit_ = std::move(f);
    loaded_ = b.text->GetValue();   // as the control gives it back (line ends)
}

bool Boxes::typed() const { return now_ && now_->text->GetValue() != loaded_; }

bool Boxes::settle() {
    if (busy_ || !now_) return true;
    Box& b = *now_;
    const auto f = edit_;
    const wxString value = b.text->GetValue();
    if (value == loaded_) {
        now_ = nullptr;
        b.text->ChangeValue(b.shown);
        return true;
    }
    const std::string refused = data_.edit_stage(slot_, f, uidef::datetext::typed(type_of(b.field), utf8(value)));
    now_ = nullptr;
    owner_.reread();   // what the table now holds, also after a refusal
    if (refused.empty()) return true;
    say(caption(b.field) + ": " + refused);
    if (!owner_.bring_back(f.record)) return false;   // the row is gone
    b.text->SetFocus();
    enter(b);
    if (now_ == &b) b.text->ChangeValue(value);
    return false;
}

// A check box has nothing to type: a click is the whole change.
void Boxes::clicked(Box& b) {
    if (new_) return;
    const wxString want = b.check->GetValue() ? "T" : "F";
    const auto put_back = [&b] { b.check->SetValue(is_true(b.shown)); };
    if (!settle()) { put_back(); return; }
    const auto record = owner_.record();
    const auto f = record ? data_.edit_begin(slot_, record, b.field) : uidef::data::EditField{};
    if (!record || !f.error.empty() || !f.editable) { put_back(); return; }
    const std::string refused = data_.edit_stage(slot_, f, utf8(want));
    owner_.reread();
    if (!refused.empty()) say(caption(b.field) + ": " + refused);
}

bool Boxes::may_close() {
    if (!settle()) return false;
    const auto n = data_.staged(slot_);
    if (!n.here) return true;
    window_->Raise();
    const Busy busy(*this);
    wxString ask = trw("{table} has {n} change(s) that are not written yet.", {{"table", title_}, {"n", std::to_string(n.here)}});
    if (n.elsewhere)
        ask += "\n\n" + trw("{n} more, made in other windows, are in the same transaction and go with them.", {{"n", std::to_string(n.elsewhere)}});
    wxMessageDialog dlg(window_, ask, trw("Close {table}", {{"table", title_}}), wxYES_NO | wxCANCEL | wxICON_QUESTION);
    dlg.SetYesNoCancelLabels(trw("Commit edits"), trw("Roll back"), trw("Keep open"));
    const int said = dlg.ShowModal();
    if (said != wxID_YES && said != wxID_NO) return false;
    say(data_.edit_finish(slot_, said == wxID_YES));
    if (!data_.staged(slot_).here) return true;
    owner_.reread();   // refused: the changes are still here to see
    return false;
}

void Boxes::allow(Box& b, bool can) {
    if (b.check) { b.check->Enable(can); return; }
    if (b.text->IsEditable() != can) b.text->SetEditable(can);
    b.text->SetBackgroundColour(can ? uidef::grid::paper_colour() : uidef::grid::locked_colour());
    b.text->Refresh();
}

// Which fields can be changed, for this row: the seam says, with why not.
void Boxes::mark_editable() {
    const auto record = owner_.record();
    std::string why;
    int open = 0;
    for (auto& b : boxes_) {
        const auto f = record && !b->locked ? data_.edit_begin(slot_, record, b->field) : uidef::data::EditField{};
        const bool can = record && !b->locked && f.error.empty() && f.editable;
        if (can) ++open;
        else if (!b->locked && (why.empty() || !f.key)) why = uidef::grid::why_locked(described(fields_, b->field), f);
        allow(*b, can);
    }
    const auto n = data_.staged(slot_);
    wxString line = owner_.where();
    if (n.here || n.elsewhere)
        line += "  " + trw("{n} change(s) not written yet: Commit edits writes them, Roll back drops them", {{"n", std::to_string(n.here + n.elsewhere)}});
    else if (record && !open && !boxes_.empty()) line += "  " + text(why);
    if (auto* frame = dynamic_cast<wxFrame*>(window_)) frame->SetStatusText(line);
}

void Boxes::show(const std::vector<uidef::grid::ShownField>& values) {
    now_ = nullptr;
    new_ = false;
    for (auto& b : boxes_) {
        b->shown.clear();
        for (const auto& v : values) if (same(v.field, b->field)) { b->shown = text(v.text); break; }
        if (b->text) { b->text->SetHint(wxEmptyString); b->text->ChangeValue(b->shown); }
        else b->check->SetValue(is_true(b->shown));
    }
    mark_editable();
    // The cursor stayed in a box while the record under it was read again.
    for (auto& b : boxes_)
        if (b->text && b->text->HasFocus())
            b->text->CallAfter([this, at = b.get()] { if (at->text->HasFocus()) enter(*at); });
}

void Boxes::focus_first() {
    for (auto& b : boxes_)
        if (b->text ? b->text->IsEditable() : b->check->IsEnabled()) { window_of(*b)->SetFocus(); return; }
}

void Boxes::begin_new(const uidef::data::NewRow& row) {
    now_ = nullptr;
    new_ = true;
    for (auto& b : boxes_) {
        std::size_t i = 0;
        while (i < row.fields.size() && !same(row.fields[i], b->field)) ++i;
        const bool can = !b->locked && i < row.fields.size();
        const bool must = can && i < row.required.size() && row.required[i];
        const std::string dflt = can && i < row.defaults.size() ? row.defaults[i] : std::string();
        b->shown.clear();
        if (b->check) b->check->SetValue(is_true(text(dflt)));
        else {
            b->text->ChangeValue(wxEmptyString);
            // The words of the Add row window (uidef_grid.cpp row_add).
            b->text->SetHint(same(b->field, row.key) ? trw("made when saved")
                             : !dflt.empty() ? trw("{value} if left blank", {{"value", dflt}})
                             : must ? trw("needs a value")
                             : can && row.types[i] == 'D' ? trw("YYYY-MM-DD") : wxString());
        }
        allow(*b, can);
    }
    focus_first();
}

std::vector<std::pair<std::string, std::string>> Boxes::new_values() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& b : boxes_) {
        if (b->check ? b->check->IsEnabled() : b->text->IsEditable())
            out.emplace_back(b->field, b->check ? std::string(b->check->GetValue() ? "T" : "F") : utf8(b->text->GetValue()));
    }
    return out;
}

// ---- Form ------------------------------------------------------------------

class Form {
public:
    Form(wxFrame* frame, uidef::data::Provider& data, const std::string& spec, int slot, const std::string& anchor, bool edit)
        : frame_(frame), data_(data), slot_(slot), table_(spec.substr(0, spec.find('.'))), edit_(edit),
          cursor_(data.cursor(spec, slot, anchor)), fields_(data.describe(slot)),   // the server knows a slot's table from its cursor
          boxes_(frame, data, slot, table_, fields_,
                 {[this] { return record(); },
                  [this] { read(at_); },
                  [this](std::uint64_t r) { return bring_back(r); },
                  [this] { return where(); }}) {
        cursor_->set_order_physical();
        if (!frame->GetStatusBar()) frame->CreateStatusBar();
        frame->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
            if (e.CanVeto() && !may_close()) { e.Veto(); return; }
            e.Skip();
        });
        // Another window may have changed the table meanwhile.
        frame->Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
            e.Skip();
            if (e.GetActive() && started_)
                frame_->CallAfter([this] { if (cursor_ && !boxes_.busy() && !boxes_.typed() && !adding_) read(at_); });
        });
        // The text size changed (ui_text_settings.cpp sends a size event).
        frame->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
            e.Skip();
            if (started_ && body_->GetCharHeight() != letters_) frame_->CallAfter([this] { lay_out(); });
        });
    }

    template <class Control> void add(Control* control, const std::string& field, bool locked) {
        const auto* d = described(fields_, field);
        if (!d && !fields_.empty()) {
            std::cout << "uidef_record: " << table_ << " has no field " << field << "; its box stays empty" << std::endl;
            control->SetToolTip(trw("{table} has no field {field}.", {{"table", table_}, {"field", field}}));
            locked = true;
        } else if (d && !d->help.empty()) control->SetToolTip(text(d->help));
        if (d && d->type == 'D') dates_.insert(control);
        if (d && d->display_width > 0) letters_wide_[control] = uidef::grid::shown_width(*d);
        boxes_.add(d ? d->name : field, control, locked || !edit_);
    }

    void buttons_in(wxPanel* panel) {
        bar_ = panel;
        auto* rows = new wxGridSizer(4, 2, 2);
        const auto button = [&](const wxString& label, auto does) {
            auto* b = new wxButton(panel, wxID_ANY, label);
            rows->Add(b, 0, wxEXPAND);
            b->Bind(wxEVT_BUTTON, [does](wxCommandEvent&) { does(); });
            return b;
        };
        first_ = button(trw("First"), [this] { go(0); });
        previous_ = button(trw("Previous"), [this] { if (at_) go(at_ - 1); });
        next_ = button(trw("Next"), [this] { go(at_ + 1); });
        last_ = button(trw("Last"), [this] { last(); });
        if (edit_) {
            add_ = button(trw("Add row"), [this] { act(uidef::grid::Do::Add); });
            delete_ = button(trw("Delete row"), [this] { act(uidef::grid::Do::Delete); });
            commit_ = button(trw("Commit edits"), [this] { act(uidef::grid::Do::Commit); });
            rollback_ = button(trw("Roll back"), [this] { act(uidef::grid::Do::RollBack); });
            commit_->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(!adding_ && can_act(uidef::grid::Do::Commit)); });
            rollback_->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(can_act(uidef::grid::Do::RollBack)); });
        }
        panel->SetSizer(rows);
    }

    void start(wxWindow* body) {
        body_ = body;
        if (!bar_) buttons_in(new wxPanel(body));
        lay_out();
        started_ = true;
        read(0);
        boxes_.focus_first();
    }

    void act(uidef::grid::Do what) {
        using uidef::grid::Do;
        if (!cursor_) return;
        if (adding_) {   // Save row and Cancel are on the buttons of Add and Roll back
            if (what == Do::Add || what == Do::Commit) save_new();
            else if (what == Do::RollBack) { adding_ = false; read(at_); }
            return;
        }
        switch (what) {
        case Do::Edit: boxes_.focus_first(); return;
        case Do::Add: begin_new(); return;
        case Do::Delete: remove(); return;
        case Do::Commit:
        case Do::RollBack: {
            if (!boxes_.settle()) return;
            const std::string said = data_.edit_finish(slot_, what == Do::Commit);
            read(at_);
            boxes_.say(said);
            boxes_.focus_first();   // the button just pressed is grey now; the keys go on working
            return;
        }
        }
    }

    bool on(wxWindow* top) const { return top == frame_ && cursor_; }
    bool can_act() const { return edit_; }
    bool can_act(uidef::grid::Do what) const {
        if (!edit_ || !cursor_) return false;
        if (adding_ || (what != uidef::grid::Do::Commit && what != uidef::grid::Do::RollBack)) return true;
        const auto n = data_.staged(slot_);
        return n.here || n.elsewhere || boxes_.typed();
    }
    void reread() { if (started_ && cursor_ && !adding_ && boxes_.settle()) read(at_); }
    void drop() { cursor_.reset(); }
    wxFrame* frame() const { return frame_; }

private:
    struct Row { std::uint64_t record = 0; std::vector<uidef::grid::ShownField> values; };

    const Row* row() const { return at_ - skip_ < rows_.size() ? &rows_[at_ - skip_] : nullptr; }
    std::uint64_t record() const { const auto* r = row(); return r ? r->record : 0; }

    wxString where() {
        wxString line = text(table_);
        if (!row()) {
            const std::string why = cursor_->status(0);   // no connection, a refused read
            return line + "  " + trw("No records.") + (why.empty() ? wxString() : "  " + text(why));
        }
        line += "  " + (ended() ? trw("Record {n} of {all}", {{"n", std::to_string(at_ + 1)}, {"all", std::to_string(skip_ + rows_.size())}})
                                : trw("Record {n}", {{"n", std::to_string(at_ + 1)}}));
        if (cursor_->states({record()}).front() == uidef::data::Cursor::RowState::DeletePending) line += "  " + trw("(to be deleted)");
        return line;
    }

    // The table ends on the page in memory.
    bool ended() const {
        const auto reach = cursor_->reach();
        return ended_ || rows_.size() < kPage || (reach && skip_ + rows_.size() >= reach);
    }

    // Reads one page; false, and nothing changes, when there is nothing there.
    bool load(std::size_t skip) {
        const auto reach = cursor_->reach();
        if (reach && skip >= reach) return false;
        std::vector<Row> rows;
        for (const auto& t : cursor_->page_from(skip, kPage)) {
            Row r;
            for (const auto& fr : t.fragments)
                if (!t.columns.empty() && fr.area_slot == t.columns[0].area_slot && fr.recno > 0) {
                    r.record = static_cast<std::uint64_t>(fr.recno);
                    break;
                }
            for (std::size_t c = 0; c < t.values.size() && c < t.columns.size(); ++c) {
                const std::string& name = t.columns[c].field.empty() ? t.columns[c].name : t.columns[c].field;
                r.values.push_back({name, uidef::grid::shown_text(described(fields_, name), t.values[c])});
            }
            rows.push_back(std::move(r));
        }
        if (rows.empty() && skip > 0) return false;
        skip_ = skip;
        rows_ = std::move(rows);
        ended_ = false;
        return true;
    }

    // Reads the table again and shows the row at this place, or the nearest.
    void read(std::size_t at) {
        bool gone = false;
        for (std::size_t skip = at / kPage * kPage; !load(skip) && skip > 0;) {
            skip -= kPage;
            at = skip + kPage - 1;
            gone = true;
        }
        if (gone) ended_ = true;
        at_ = rows_.empty() ? 0 : std::min(at, skip_ + rows_.size() - 1);
        show();
    }

    void go(std::size_t at) {
        if (!cursor_ || adding_ || !boxes_.settle()) return;
        if (at < skip_ || at >= skip_ + rows_.size()) {
            const std::size_t skip = at / kPage * kPage;
            if (!load(skip)) { load(skip_); ended_ = true; show(); return; }   // the page before ended at the last row
        }
        at_ = at;
        show();
    }

    // How many rows there are is not known, so look: pages twice as far each
    // time, then halve the gap.
    void last() {
        if (!cursor_ || adding_ || !boxes_.settle()) return;
        const wxBusyCursor wait;
        std::size_t have = skip_ / kPage, none = have + 1;
        const auto there = [this](std::size_t page) { return load(page * kPage); };
        if (!ended()) {
            for (std::size_t step = 1; there(none); step *= 2) { have = none; if (ended()) break; none = have + step; }
            while (!ended() && have + 1 < none) {
                const std::size_t mid = have + (none - have) / 2;
                (there(mid) ? have : none) = mid;
            }
            there(have);
            ended_ = true;
        }
        at_ = rows_.empty() ? 0 : skip_ + rows_.size() - 1;
        show();
    }

    bool bring_back(std::uint64_t r) {
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].record == r) { if (at_ != skip_ + i) { at_ = skip_ + i; show(); } return true; }
        return false;
    }

    void show() {
        adding_ = false;
        boxes_.show(row() ? row()->values : std::vector<uidef::grid::ShownField>{});
        first_->Enable(at_ > 0);
        previous_->Enable(at_ > 0);
        const bool more = row() && !(ended() && at_ + 1 >= skip_ + rows_.size());
        next_->Enable(more);
        last_->Enable(more);
        if (!edit_) return;
        add_->SetLabel(trw("Add row"));
        rollback_->SetLabel(trw("Roll back"));
        add_->Enable();
        delete_->Enable(row() != nullptr);
    }

    void begin_new() {
        if (!boxes_.settle()) return;
        const auto fresh = data_.row_add_begin(slot_);
        if (!fresh.error.empty() || !fresh.reason.empty()) { boxes_.say(fresh.error.empty() ? fresh.reason : fresh.error); return; }
        adding_ = true;
        add_->SetLabel(trw("Save row"));
        rollback_->SetLabel(trw("Cancel"));
        for (wxButton* b : {first_, previous_, next_, last_, delete_}) b->Disable();
        boxes_.begin_new(fresh);
        frame_->SetStatusText(text(table_) + "  " + trw("New row: Save row writes it, Cancel drops it"));
    }

    bool save_new() {
        std::string key;
        const std::string refused = data_.row_add(slot_, boxes_.new_values(), key);
        if (!refused.empty()) { boxes_.say(refused); return false; }
        // A new row comes last in the order this form reads.
        const auto added = data_.row_of_key(slot_, key);
        adding_ = false;
        read(at_);
        last();
        if (added) (void)bring_back(added);
        return true;
    }

    void remove() {
        if (!boxes_.settle() || !record()) return;
        const auto r = data_.row_delete_begin(slot_, record());
        if (!r.error.empty() || !r.editable) { boxes_.say(r.error.empty() ? r.reason : r.error); return; }
        {
            const Boxes::Busy busy(boxes_);
            wxMessageDialog sure(frame_, trw("Delete {row}?", {{"row", r.text}}) + "\n\n" + trw("It is staged: Commit edits removes the row, Roll back keeps it."),
                                 trw("Delete row"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
            uidef::words::name_buttons(sure);
            if (sure.ShowModal() != wxID_YES) return;
        }
        const std::string refused = data_.row_delete(slot_, r);
        read(at_);
        if (!refused.empty()) boxes_.say(refused);
    }

    bool may_close() {
        if (!cursor_) return true;
        if (adding_) {
            const Boxes::Busy busy(boxes_);
            wxMessageDialog dlg(frame_, trw("The new row is not saved."), trw("Close {table}", {{"table", table_}}), wxYES_NO | wxCANCEL | wxICON_QUESTION);
            dlg.SetYesNoCancelLabels(trw("Save row"), trw("Drop it"), trw("Keep open"));
            const int said = dlg.ShowModal();
            if (said == wxID_YES) { if (!save_new()) return false; }
            else if (said == wxID_NO) { adding_ = false; read(at_); }
            else return false;
        }
        return boxes_.may_close();
    }

    // ---- room for the letters ----
    // An imported form has fixed positions, measured with FoxPro's letters. Ours
    // are often larger, so its rows would overlap and its labels run into their
    // boxes. The whole drawing is stretched just enough that they do not; the
    // proportions stay the designer's. A form laid out by sizers needs none of it.
    struct Placed { wxWindow* w; wxRect at; };

    void lay_out() {
        letters_ = body_->GetCharHeight();
        if (body_->GetSizer()) {
            // No size was designed: a box is as wide as its field, up to 40 letters.
            for (const auto& [w, letters] : letters_wide_)
                if (dynamic_cast<wxTextCtrl*>(w) && !dynamic_cast<wxTextCtrl*>(w)->IsMultiLine())
                    w->SetMinSize(wxSize((std::clamp(letters, 4, 40) + 4) * body_->GetCharWidth(), -1));
            if (scrolled()) scrolled()->FitInside();
            grow_to(body_->GetSizer()->CalcMin());
            return;
        }
        if (placed_.empty())
            for (wxWindow* w : body_->GetChildren())
                if (w != bar_ || w->GetPosition() != wxPoint(0, 0)) placed_.push_back({w, wxRect(w->GetPosition(), w->GetSize())});
        const auto leaf = [](wxWindow* w) {
            return dynamic_cast<wxTextCtrl*>(w) || dynamic_cast<wxStaticText*>(w) || dynamic_cast<wxCheckBox*>(w);
        };
        // R25: a character of a FoxPro box is 7 pixels wide.
        double wide = std::max(1.0, body_->GetTextExtent("X").x / 7.0), high = 1.0;
        for (const auto& a : placed_)
            for (const auto& b : placed_) {
                if (a.w == b.w || !leaf(a.w) || !leaf(b.w)) continue;
                const wxSize need = a.w->GetBestSize();
                const int down = b.at.y - a.at.y, right = b.at.x - a.at.x;
                if (std::abs(down) < 12) {
                    if (right > 0 && dynamic_cast<wxStaticText*>(a.w)) wide = std::max(wide, double(need.x + 6) / right);
                } else if (down > 0 && std::abs(right) < 12) {
                    const auto* t = dynamic_cast<wxTextCtrl*>(a.w);
                    high = std::max(high, double((t && t->IsMultiLine() ? a.at.height : need.y) + 3) / down);
                }
            }
        wide = std::min(wide, 4.0);
        high = std::min(high, 4.0);
        const wxPoint from = scrolled() ? scrolled()->CalcScrolledPosition(wxPoint(0, 0)) : wxPoint(0, 0);
        wxSize all(0, 0);
        const auto put = [&](wxWindow* w, int x, int y, int width, int height) {
            w->SetSize(from.x + x, from.y + y, width, height);
            all.IncTo(wxSize(x + width, y + height));
        };
        // FoxPro shows a date in two digits less than we do.
        const int margin = 4 * body_->GetCharWidth();
        const int date = body_->GetTextExtent("0000-00-00").x + margin;
        const int one = body_->GetTextExtent("M").x + margin;   // a one-letter field shows its letter
        const auto by = [](int n, double f) { return static_cast<int>(std::lround(n * f)); };
        for (const auto& p : placed_) {
            wxSize size = p.w->GetBestSize();
            const auto* t = dynamic_cast<wxTextCtrl*>(p.w);
            if (p.w == bar_) size = bar_->GetSizer()->GetMinSize();
            else if (t) size = wxSize(std::max(by(p.at.width, wide), dates_.count(p.w) ? date : one), t->IsMultiLine() ? by(p.at.height, high) : size.y);
            else if (!leaf(p.w)) size = wxSize(by(p.at.width, wide), by(p.at.height, high));
            put(p.w, by(p.at.x, wide), by(p.at.y, high), size.x, size.y);
        }
        if (std::none_of(placed_.begin(), placed_.end(), [this](const Placed& p) { return p.w == bar_; })) {
            const wxSize size = bar_->GetSizer()->GetMinSize();
            put(bar_, 10, all.y + 12, size.x, size.y);
        }
        bar_->Layout();
        all.IncBy(10, 10);
        if (scrolled()) scrolled()->SetVirtualSize(all);
        grow_to(all);
    }

    // The window grows to show the whole form, as far as the screen goes.
    void grow_to(const wxSize& all) {
        const int screen = wxDisplay::GetFromWindow(frame_);
        const wxSize room = wxDisplay(screen == wxNOT_FOUND ? 0u : static_cast<unsigned>(screen)).GetClientArea().GetSize();
        const wxSize edge = frame_->GetSize() - frame_->GetClientSize();
        wxSize want = all;
        if (started_ || body_->GetSizer()) want.IncTo(frame_->GetClientSize());
        want.DecTo(room - edge);
        frame_->SetClientSize(want);
    }

    wxScrolledWindow* scrolled() const { return dynamic_cast<wxScrolledWindow*>(body_); }

    wxFrame* frame_;
    uidef::data::Provider& data_;
    int slot_;
    std::string table_;
    bool edit_;
    std::unique_ptr<uidef::data::Cursor> cursor_;
    std::vector<FieldDescription> fields_;
    Boxes boxes_;
    std::vector<Row> rows_;          // one page, from row skip_ on
    std::size_t skip_ = 0, at_ = 0;  // at_: the row shown, from the top of the table
    bool ended_ = false;             // looked past this page and found nothing
    bool adding_ = false, started_ = false;
    wxWindow* body_ = nullptr;
    wxPanel* bar_ = nullptr;
    wxButton *first_ = nullptr, *previous_ = nullptr, *next_ = nullptr, *last_ = nullptr;
    wxButton *add_ = nullptr, *delete_ = nullptr, *commit_ = nullptr, *rollback_ = nullptr;
    std::set<wxWindow*> dates_;
    std::map<wxWindow*, int> letters_wide_;   // what DESCRIBE says each field needs
    std::vector<Placed> placed_;     // the drawing as designed
    int letters_ = 0;
};

namespace {
// Never freed before the program ends: handlers of windows that may still be
// closing point into a form. clear() drops what must go earlier, its cursor.
std::vector<std::unique_ptr<Form>> g_forms;
Form* of(wxWindow* top) {
    for (const auto& f : g_forms) if (f->on(top)) return f.get();
    return nullptr;
}
} // namespace

Form& form(wxFrame* frame, uidef::data::Provider& data, const std::string& spec, int slot,
           const std::string& anchor, bool edit) {
    g_forms.push_back(std::make_unique<Form>(frame, data, spec, slot, anchor, edit));
    Form* f = g_forms.back().get();
    frame->Bind(wxEVT_DESTROY, [f](wxWindowDestroyEvent& e) {
        e.Skip();
        if (e.GetEventObject() == f->frame()) f->drop();
    });
    return *f;
}
void box(Form& f, wxTextCtrl* control, const std::string& field, bool locked) { f.add(control, field, locked); }
void box(Form& f, wxCheckBox* control, const std::string& field, bool locked) { f.add(control, field, locked); }
void buttons_in(Form& f, wxPanel* panel) { f.buttons_in(panel); }
wxPanel* buttons(Form& f, wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    f.buttons_in(panel);
    return panel;
}
void start(Form& f, wxWindow* body) { f.start(body); }

bool can_act(wxWindow* top) { const Form* f = of(top); return f && f->can_act(); }
bool can_act(wxWindow* top, uidef::grid::Do what) { const Form* f = of(top); return f && f->can_act(what); }
void act(wxWindow* top, uidef::grid::Do what) { if (Form* f = of(top)) f->act(what); }

void read_all_again() { for (const auto& f : g_forms) f->reread(); }

void clear() { for (const auto& f : g_forms) f->drop(); }

} // namespace uidef::record
